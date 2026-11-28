# BỘ GÕ TIẾNG VIỆT — ĐẶC TẢ SẢN PHẨM VÀ TRIỂN KHAI

**Tên hiển thị:** Bộ gõ tiếng Việt  
**Executable chính:** `bogotiengviet.exe`  
**Bản đặc tả:** 1.0, ngày 28/11/2026  
**Mục đích:** tài liệu đầu vào để Claude Code triển khai phần mềm Windows thật.  
**Chuẩn giao diện:** `reference/gotv.png`, ảnh Home được người dùng chọn.  
**Công nghệ chốt:** C++20, Win32 API, Direct2D, DirectWrite, SQLite; TSF cho tích hợp nhập liệu.

## 0. Cách đọc và mức hoàn thành của bộ bàn giao

Đây là đặc tả triển khai, hợp đồng dữ liệu/API, bộ ca nghiệm thu và bản mô phỏng tương tác. Các file này chưa phải bộ gõ Windows đã biên dịch. Không suy ra từ việc prototype chạy đúng rằng TSF, hook hoặc installer đã chạy đúng.

- `prototype/bogotiengviet-prototype.html`: mở trực tiếp bằng trình duyệt để xem và thử sáu trang. Prototype không cài bộ gõ, không sửa Registry, không gọi API giọng nói. Phạm vi mô phỏng và dữ liệu lưu được ghi trong README cạnh file.
- `spec/engine_contract.md`: quy tắc lõi và cách diễn giải sự kiện bàn phím.
- `tests/golden_cases.json`: ca kỳ vọng có cấu hình, đầu vào và đầu ra. Đây là đầu vào cho test runner phải được lập trình; không phải báo cáo test engine production đã vượt qua.
- `database/schema.sql`: schema SQLite khởi tạo; `macro-import-example.json`: ví dụ nhập từ điển.
- `contracts/`: giao diện C++ và hợp đồng gateway phát âm; cần triển khai phần thân.
- `research/windows_architecture.md`: ràng buộc Windows đã đối chiếu với nguồn chính thức.
- `CLAUDE_CODE_PROMPT.md`: chỉ dẫn có thể giao trực tiếp cho Claude Code.
- `installer/INSTALLER_SPEC.md`: đặc tả bộ cài, nâng cấp và gỡ cài đặt.

**Thứ tự ưu tiên khi có khác biệt:** yêu cầu mới của người dùng → quyết định trong SPEC này và engine contract → golden cases đã duyệt → ảnh giao diện → hành vi prototype. Prototype được phép mô phỏng một tập quy tắc nhỏ hơn lõi production; không dùng JavaScript demo làm chuẩn đầy đủ của tiếng Việt. Nếu hai tài liệu đặc tả mâu thuẫn, ghi vấn đề vào `DECISIONS.md` và sửa đồng bộ trước khi lập trình nhánh đó.

## 1. Phần mềm là gì, dùng để làm gì?

Đây là bộ gõ tiếng Việt chạy nền trên Windows, giúp người dùng gõ Telex/VNI trong các ứng dụng có đường nhập liệu tương thích. Nó kết hợp công cụ gõ hằng ngày, thanh hướng dẫn phím cho người mới học, từ điển gõ tắt, cấu hình riêng từng ứng dụng và đọc từ tiếng Việt sau khi kết thúc bằng Space.

Home là trung tâm điều khiển. Người dùng có thể đóng cửa sổ Home để tiếp tục gõ qua biểu tượng khay hệ thống. Tắt tiếng Việt chỉ đổi chế độ xử lý phím; lệnh **Thoát hoàn toàn** mới dừng tiến trình nền và nhường xử lý nhập liệu.

### 1.1 Mục tiêu chất lượng

1. Đầu ra không bị lặp, mất hoặc đảo ký tự do cùng một phím được xử lý hai lần.
2. Dấu thanh đặt đúng theo quy tắc được chọn, kể cả khi thêm dấu sau nguyên âm nhưng trước phụ âm cuối.
3. Không làm hỏng nội dung khi đổi ứng dụng, di chuyển con trỏ, chọn văn bản, Undo, dán hoặc mất composition.
4. Giao diện gọn, phẳng, màu đỏ chủ đạo, đọc rõ tiếng Việt ở DPI cao.
5. Lõi nhập liệu hoạt động offline; kết nối mạng chỉ phát sinh khi người dùng bật phát âm bằng dịch vụ ngoài và đã cấu hình.
6. Từ điển và cấu hình thuộc về người dùng, có thể sao lưu và phục hồi.

Các chuỗi lỗi người dùng nêu như `naày`, `lôỗi`, `tiêếng` có thể liên quan đến nhiều lớp: hai bộ gõ cùng hoạt động, một phím đi qua hai đường xử lý, thao tác thay thế không được ứng dụng áp dụng đúng, hoặc logic chuyển dấu. Không chẩn đoán nguyên nhân duy nhất từ ảnh hay chuỗi chữ. Yêu cầu kỹ thuật là loại bỏ các lỗi tái hiện được và báo đúng giới hạn của từng adapter; không quảng cáo bảo đảm tương thích mọi ô nhập của mọi phần mềm.

### 1.2 Phạm vi nền tảng và công nghệ

| Thành phần | Quyết định triển khai |
|---|---|
| Phát hành đầu | Windows 11 x64; chạy được trong ứng dụng x64 và x86 thông qua DLL phù hợp |
| Windows 10 x64 | Nhánh tương thích cần kiểm tra riêng, chỉ ghi hỗ trợ sau khi vượt ma trận test |
| ARM64 / Windows x86 | Chưa nằm trong bộ cài đầu; không suy ra hỗ trợ từ giả lập x64 |
| UI | Win32 window/message loop, Direct2D vẽ giao diện, DirectWrite vẽ chữ |
| Text controls | Ưu tiên EDIT/RichEdit native cho nhập văn bản, lựa chọn và khả năng truy cập; không tự viết editor hoàn chỉnh nếu không cần |
| Core | Thư viện C++20 độc lập với UI và Windows handles |
| Tích hợp hệ thống | TSF text service là đường chính; hook/floating composer là lựa chọn tương thích có điều kiện |
| Từ điển | SQLite cục bộ + snapshot bất biến trong RAM |
| Âm thanh | Provider interface; Windows SAPI nếu có giọng phù hợp, HTTP gateway nếu cấu hình |
| Build | MSVC + Windows SDK + CMake; dependency được khóa phiên bản/hash |
| Bộ cài | Inno Setup; một file Setup cài EXE, các TIP DLL và thành phần đăng ký |

Không sử dụng Electron, Chromium/WebView để chạy giao diện production; không thêm Qt, JUCE, .NET runtime hay dịch vụ nền đặc quyền chỉ để dựng Home. HTML đi kèm là tài liệu mô phỏng.

Đề xuất Rust core/C ABI và IMK/Fcitx5/IBus/WASM trước đó được giữ thành hướng mở rộng. V1 Windows chốt C++ theo yêu cầu hiện tại. Thiết kế interface độc lập để sau này thêm C ABI hoặc thay core mà không buộc viết lại UI; không yêu cầu đóng gói Rust/Python vào runtime. Python có thể dùng làm oracle/test tooling.

## 2. Danh mục chức năng và mặc định

### 2.1 Chức năng bắt buộc của bản sử dụng chính

| Nhóm | Chức năng | Mặc định lần đầu |
|---|---|---|
| Ngôn ngữ | Bật/tắt tiếng Việt, phím tắt, tray | Bật sau khi người dùng chọn bộ gõ trong Windows |
| Kiểu gõ | Telex, VNI; đổi ngay tại ranh giới token | Telex |
| Hoàn tác dấu để gõ Anh | Lặp phím điều khiển đang có tác dụng, `doww → dow` | Bật |
| Unicode | Đầu ra Unicode NFC | NFC |
| Dấu thanh | Hai cách đặt dấu, có ví dụ rõ | `hòa`, `thúy` |
| Kiểm tra cấu trúc âm tiết | Kiểm tra khả năng biến đổi hợp lệ, không tự viết lại cả câu | Bật |
| Khôi phục từ không hợp lệ | Chỉ restore raw khi validator trả INVALID tại commit; UNKNOWN giữ chữ hiển thị | Bật |
| Gõ tự do | Cho phép nhập dấu sau nguyên âm trước/sau phụ âm cuối theo luật | Bật |
| Tập gõ | Bar gợi ý cạnh caret, tooltip, bài luyện trong app | Bật gợi ý như ảnh |
| Gõ tắt | SQLite, CRUD, tìm, nhập/xuất, scope theo app | Bật như ảnh |
| Phát âm | Đọc sau Space, cấu hình nhà cung cấp, test, hàng đợi | Tắt; chưa có API |
| Ứng dụng | Hồ sơ, kế thừa mặc định, loại trừ, chọn adapter | Không áp preset chưa kiểm chứng |
| Tương thích | TSF, hook opt-in, cửa sổ soạn nổi, Copy Unicode | TSF/Auto theo khả năng đã xác minh |
| Công cụ clipboard | Chuyển NFC/NFD, bảng mã; chuyển thủ công và xem trước | Không tự thay clipboard |
| Hệ thống | Single instance, tray, startup tùy chọn, backup, chẩn đoán | Không tự bật startup |

Các giá trị mặc định là quyết định thiết kế của bản đặc tả, chưa phải lựa chọn người dùng đã thao tác. Hai checkbox **Gõ tắt** trên Home cùng liên kết một state duy nhất.

### 2.2 Chức năng nâng cao đã được giữ trong kế hoạch đầy đủ

Simple Telex, VIQR, Quick Telex, `w → ư`, `[`/`]`, bảo vệ chữ HOA, viết hoa đầu câu, macro có số, macro khi tắt tiếng Việt, sửa từ đã gõ và các bảng mã cũ đều có vị trí cấu hình và nhiệm vụ triển khai. Chúng được làm sau khi Telex/VNI chính vượt kiểm thử, mặc định tắt với các phím tắt mở rộng có thể xung đột khi viết mã.

**Không tạo checkbox giả:** khi module chưa hoàn thiện, UI phải ghi rõ “Chưa khả dụng trong bản này” và disable. Một bản còn thiếu chức năng bắt buộc chỉ được gọi là bản phát triển. Bản mở rộng đầy đủ chỉ được công bố sau khi từng lựa chọn có bảng quy tắc, golden test và test adapter; không coi việc có nút trên màn hình là đã triển khai.

## 3. Quy chuẩn giao diện theo ảnh đã chọn

### 3.1 Bố cục Home

Giữ cấu trúc ngang của `gotv.png`; bỏ hậu tố thử nghiệm `— 02 · Thanh ngang` khỏi tên phần mềm phát hành.

1. **Thanh tiêu đề:** icon bàn phím, “Bộ gõ tiếng Việt”, nút thu nhỏ/phóng to/đóng chuẩn Windows.
2. **Điều hướng ngang:** Tổng quan · Kiểu gõ · Tập gõ · Gõ tắt · Ứng dụng · Cài đặt. Tab đang chọn có chữ/icon đỏ và gạch chân đỏ.
3. **Hàng điều khiển nhanh:** công tắc “Tiếng Việt đang bật”, Telex/VNI, checkbox “Gợi ý tập gõ”, checkbox “Gõ tắt”.
4. **Vùng Gõ thử:** tiêu đề, bar gợi ý ngay trên dòng chữ, ô nhập native. Không đặt bar thành thẻ cài đặt ở nơi xa ô nhập.
5. **Ba khu vực dưới:** Gõ tắt · Giọng nói · Theo ứng dụng, chia bằng đường dọc mảnh.
6. **Thanh trạng thái:** “Unicode NFC”; phím đổi chế độ thực tế đang cấu hình; cảnh báo ngắn nếu tích hợp hệ thống chưa sẵn sàng.

### 3.2 Màu, kích thước và thành phần

| Token | Giá trị thiết kế |
|---|---|
| Đỏ chính | `#C60024` |
| Đỏ đậm tiêu đề | `#B50020` |
| Nền ứng dụng | `#F3F4F6` |
| Vùng nhập / bề mặt | `#FFFFFF` |
| Chữ chính | `#161719` |
| Chữ phụ | `#5E626A` |
| Đường phân cách | `#D4D7DC` |
| Nền gợi ý | `#FFF0F3` |
| Viền gợi ý | `#EAB8C1` |
| Font | Segoe UI, fallback hệ thống có tiếng Việt |
| Lưới | Đơn vị 4 DIP, khoảng cách chính 16/24 DIP |
| Bo góc | 4–8 DIP, hạn chế bóng và hiệu ứng |
| Cửa sổ khởi tạo | Khoảng 1040 × 700 DIP, giới hạn theo work area |
| Kích thước tối thiểu | Khoảng 800 × 560 DIP; nội dung có thể cuộn khi cần |

Đây là token thiết kế để code, không phải phép đo tuyệt đối suy ra từ ảnh raster. Ở 100/125/150/200% DPI phải tính lại layout theo DIP, không phóng bitmap. Font thường khoảng 14 DIP, tiêu đề nhóm 20–22 DIP; không hy sinh dấu tiếng Việt để tiết kiệm chiều cao. Chuẩn hóa trạng thái normal/hover/pressed/disabled/focus; phím Tab và Space phải sử dụng được các điều khiển.

Hạn chế animation, không loop render 60 FPS khi không có thay đổi. Icon là geometry vector đơn giản hoặc resource có giấy phép; không lấy ảnh screenshot cắt thành nút. Titlebar tùy biến vẫn phải giữ hit testing, resize, system menu, Alt+F4 và hành vi phóng to; có thể dùng nonclient chuẩn nếu tùy biến chưa đạt.

### 3.3 Hành vi chính xác của Home

| Điều khiển | Khi sử dụng | Kết quả |
|---|---|---|
| Công tắc tiếng Việt | Bấm hoặc phím đổi chế độ | Chốt composition hiện có an toàn, đổi trạng thái; đồng bộ tray và tab khác |
| Telex/VNI | Chọn kiểu mới | Không diễn giải lại từ cũ; commit/reset token rồi dùng kiểu mới cho token tiếp theo |
| Gợi ý tập gõ | Bật/tắt | Chỉ ảnh hưởng gợi ý; tắt không làm mất khả năng gõ tiếng Việt |
| Gõ tắt ở trên/dưới | Bật/tắt một trong hai | Cả hai checkbox đổi cùng lúc; mọi view dùng cùng AppState |
| Mở từ điển | Bấm | Chuyển tab Gõ tắt, focus ô tìm hoặc danh sách |
| Đọc sau phím Space | Bật khi chưa cấu hình | Mở phần Giọng nói để chọn provider; hiển thị chưa sẵn sàng, không giả báo đang đọc |
| Cấu hình API | Bấm | Mở Cài đặt → Giọng nói; giữ nội dung ô gõ thử trong phiên |
| Quản lý | Bấm | Mở Ứng dụng; ưu tiên app hoạt động trước khi Home được mở |
| Ctrl+Alt+U trong khu vực ứng dụng | Phím tắt đề xuất | Mở cấu hình cho ứng dụng hiện tại; có nhãn giải thích và cho đổi phím |
| Đóng Home | Nút X | Thu về tray nếu ứng dụng còn bật chế độ chạy nền; lần đầu có thông báo ngắn |

`Ctrl+Shift` chỉ gồm modifier. Không triển khai như một hotkey có virtual key giả. Theo dõi chuỗi nhấn/thả, chỉ toggle khi tổ hợp kết thúc mà không có phím thứ ba; `Ctrl+Shift+C` không được đổi tiếng Việt. Cho người dùng đổi sang Alt+Z hoặc tổ hợp khác; nếu đăng ký xung đột, báo và giữ cấu hình cũ. Không sửa phím tắt của Windows hay ứng dụng khác.

## 4. Mô tả chi tiết sáu trang và các hộp thoại

### 4.1 Tổng quan

Trang này đủ điều khiển thường xuyên và ô thử chữ. Người dùng không phải mở Settings chỉ để đổi Telex/VNI hoặc bật gõ tắt. Trạng thái phân biệt rõ **bật tiếng Việt trong cấu hình** và **bộ gõ đã được Windows kích hoạt**. Nếu TIP chưa chọn, hiển thị một dòng “Chọn Bộ gõ tiếng Việt trong danh sách bàn phím Windows” kèm hướng dẫn; không ghi “Đang hoạt động toàn hệ thống”.

Ô Gõ thử production nên là RichEdit native để kiểm chứng cùng TSF path như ứng dụng ngoài. Không gọi core lần thứ hai trong WM_CHAR khi TSF đã chuyển đổi chữ. Test engine thô thuộc cửa sổ chẩn đoán riêng, có adapter độc lập và không đi qua TIP lần nữa.

### 4.2 Kiểu gõ

- Chọn Telex hoặc VNI ở hàng đầu, có bảng phím và một ô thử ngay trong trang.
- “Kiểu gõ khác” chứa Simple Telex và VIQR khi đã được triển khai.
- “Cách đặt dấu”: hai radio với ví dụ `hòa, thúy` và `hoà, thuý`; không chỉ ghi “cũ/mới” dễ hiểu khác nhau.
- “Kiểm tra cấu trúc từ” và “Cho phép gõ dấu linh hoạt” có mô tả ngắn. Spell check ở đây không là kiểm tra ngữ nghĩa hay sửa văn phong.
- “Khôi phục phím khi từ không hợp lệ”: option riêng, chỉ áp tại commit khi luật xác định không hợp lệ; không tự đoán tiếng Anh để thắng một từ Việt hợp lệ.
- “Lặp phím để trả về chữ gốc”: bật sẵn, ví dụ `doww → dow`.
- Nhóm nâng cao: Quick Telex, `w → ư`, `[`/`]`, bảo vệ chữ HOA, viết hoa đầu câu, cho âm cuối k trong nhóm từ mượn đã có test.
- Nút khôi phục mặc định chỉ tác động trang này; không xóa từ điển.

### 4.3 Tập gõ

Có hai nhóm chức năng độc lập:

**Gợi ý khi gõ ở ứng dụng:** bật bar, hiện công thức đầy đủ, hiện dấu thanh, cỡ chữ nhỏ/vừa/lớn, vị trí trên caret hoặc dưới nếu không đủ chỗ. Bar không giành focus, không chiếm phím mũi tên/Space của ứng dụng. V1 hiển thị và tooltip là bắt buộc; bấm chip để nhập chỉ là tiện ích có điều kiện khi range còn xác minh được.

**Bài luyện trong chương trình:** lựa chọn Telex/VNI; bài nguyên âm có dấu, dấu thanh, từ và câu ngắn. Mỗi bài có văn bản đích, ô nhập, Bắt đầu/Làm lại, độ chính xác và WPM khi kết thúc. Chỉ lưu thống kê buổi luyện người dùng chủ động thực hiện. Định nghĩa WPM = số ký tự hiển thị đúng / 5 / số phút; độ chính xác phải thống nhất trên grapheme. Không lấy số liệu gõ trong ứng dụng khác làm thành tích.

Ví dụ khi đang gõ `o`:

| Kiểu | Chip phải hiện | Tooltip hoặc nhãn bổ sung |
|---|---|---|
| Telex | `ơ = o + w` | Đã có o, nhấn w để thành ơ |
| Telex | `ô = o + o` | Đã có o, nhấn thêm o để thành ô |
| VNI | `ơ = o + 7` | Đã có o, nhấn 7 để thành ơ |
| VNI | `ô = o + 6` | Đã có o, nhấn 6 để thành ô |

Không chỉ hiện `ơ`/`ô` rồi bắt người mới rê chuột mới biết phím. Công thức đầy đủ là nội dung chính của bar. Khi đã có `ô`, gợi ý sắc là phím tiếp theo `s`/`1`, không yêu cầu gõ lại `oo`/`o6`.

### 4.4 Gõ tắt

Thanh đầu có checkbox bật, ô tìm và Thêm mục. Danh sách có Từ gõ tắt, Nội dung mở rộng, Phạm vi, Bật/tắt, Sửa, Xóa. Có lọc tất cả/toàn cục/theo ứng dụng và số mục thực tế từ DB, không đặt con số minh họa vào production.

Hộp Thêm/Sửa gồm:

1. Từ gõ tắt: 1–64 ký tự, không chứa khoảng trắng, NUL hoặc ký tự điều khiển.
2. Nội dung mở rộng: 1–4096 ký tự; cho phép nhiều dòng, nhưng adapter phải kiểm tra khả năng chèn.
3. Phạm vi: toàn cục hoặc profile ứng dụng cụ thể.
4. Phân biệt hoa/thường và kiểu viết hoa: giữ nguyên nội dung đã lưu mặc định; tùy chọn thích nghi theo alias.
5. Phím kích hoạt: Space mặc định; Enter/Tab/dấu câu chỉ khi người dùng chọn.
6. Bật/tắt mục, mô tả ngắn.

Alias trùng trong cùng phạm vi phải báo rõ và cho sửa mục hiện có. Import có bước xem trước số thêm/trùng/lỗi; người dùng chọn bỏ qua hoặc thay thế trùng; commit toàn bộ trong transaction. Nhận JSON theo schema đi kèm và TXT `khóa=giá trị`, tách ở dấu `=` đầu tiên. Export UTF-8. Không chạy nội dung import như SQL hay script.

“Từ điển” ở yêu cầu này chủ yếu là **từ điển gõ tắt**. Từ vựng hỗ trợ kiểm tra âm tiết, nếu có, là tập dữ liệu khác với nguồn và giấy phép riêng; không coi 3 macro mẫu là từ điển ngôn ngữ đầy đủ.

### 4.5 Ứng dụng

Danh sách profile đã cấu hình, tìm theo tên/file, danh sách ứng dụng đang mở có nút Làm mới, và Thêm thủ công bằng chọn file `.exe`. Tên file dễ đọc là label; định danh ưu tiên đường dẫn đầy đủ hoặc package family, không dựa vào tiêu đề cửa sổ đang thay đổi.

Editor profile có:

- Bật profile, loại trừ hoàn toàn bộ gõ.
- Tiếng Việt bật/tắt/kế thừa; Telex/VNI/kế thừa.
- Gợi ý, gõ tắt, giọng nói, sửa từ cũ: bật/tắt/kế thừa.
- Đường nhập: Auto đã kiểm chứng / TSF / hook tương thích / soạn nổi / tắt.
- Đầu ra Unicode trực tiếp hoặc clipboard khi được chọn rõ ràng.
- Độ trễ tương thích tùy chọn, ghi đơn vị ms; không đặt tên “ACK”.
- Chẩn đoán đang dùng đường nào và lý do fallback, không chứa nội dung người dùng đã gõ.

Thứ tự áp dụng: loại trừ rõ ràng → profile full path/package cụ thể → profile tên EXE → mặc định. Nếu có hai mức cùng khớp, chọn mức cụ thể nhất; không trộn ngẫu nhiên các profile. Preset Chrome, Firefox, terminal, editor hoặc game chỉ là đề xuất ban đầu và phải ghi trạng thái kiểm chứng theo phiên bản; không gán hành vi cố định cho cả một hãng trình duyệt.

### 4.6 Cài đặt

Các phần: Chung, Giọng nói, Tương thích, Chuyển bảng mã, Sao lưu, Chẩn đoán, Giới thiệu.

**Chung:** chạy cùng Windows opt-in; thu về tray; phím đổi Việt/Anh; mở Home; mở profile app; báo âm khi chuyển chế độ; hiển thị thông báo; ngôn ngữ giao diện tiếng Việt. Âm báo chuyển chế độ khác với đọc từ.

**Giọng nói:** provider, endpoint đầy đủ, khóa che ký tự, giọng `vi-VN`, tốc độ, âm lượng, Test kết nối và Đọc thử. Một câu mẫu cố định cho test; chỉ dùng nội dung người dùng nhập ở ô thử khi họ chọn. Có trạng thái chưa cấu hình/đã cấu hình/đang đọc/lỗi và nút Dừng đọc.

**Tương thích:** hướng dẫn chọn bộ gõ Windows, sửa đăng ký thành phần của chính ứng dụng, các fallback đã hỗ trợ. Không can thiệp vào cài đặt bộ gõ khác; nếu nghi có hai bộ gõ, đề nghị người dùng tạm tắt một để kiểm tra.

**Chuyển bảng mã:** nguồn, đích, ô văn bản, xem trước, Sao chép kết quả. Unicode NFC/NFD, TCVN3, VNI Windows theo bảng ánh xạ đã kiểm chứng. Phân biệt kiểu gõ VNI với bảng mã VNI Windows. Tự nhận bảng mã chỉ là gợi ý; người dùng chọn lại được. Không thay clipboard hoặc file ngay khi chưa bấm chuyển/sao chép.

**Sao lưu:** export từ điển, backup cấu hình + DB, phục hồi có xem trước, giữ bản cũ trước migration. Không export API key mặc định. Chức năng “Khôi phục mặc định” phải tách rõ reset cài đặt và xóa dữ liệu.

**Chẩn đoán:** phiên bản app/core, OS build, DPI, kiến trúc app đích, adapter, mã lỗi, độ trễ đo được, export log đã bỏ dữ liệu nhạy cảm. Debug gõ chỉ hoạt động trong ô test có chủ đích, không ghi toàn bộ phím toàn hệ thống.

## 5. Các luồng dùng mẫu để mô phỏng và nghiệm thu

### A. Gõ tiếng Việt thông thường

Mở Home → chọn Telex → bật tiếng Việt → chọn bộ gõ trong Windows nếu chưa chọn → mở Notepad → gõ `tieengs` → thấy `tiếng`. Gõ thêm Space chỉ tạo một dấu cách. Chuyển VNI ở ranh giới từ → `tie6ng1` → `tiếng`.

### B. Học phím

Bật Gợi ý tập gõ → gõ `o` → xuất hiện hai chip Telex ngay trên caret → nhấn `w` → chữ trở thành `ơ`, bar cập nhật theo chữ mới. Khi xuống cuối màn hình, bar đặt dưới caret. Khi mất focus hoặc không lấy được vị trí hợp lệ, bar ẩn.

### C. Gõ tiếng Anh khi Telex đang bật

| Phím đã gõ | Hiển thị yêu cầu |
|---|---|
| `d` | d |
| `do` | do |
| `dow` | dơ |
| `doww` | dow |
| `dowwnload` | download |

Sau khi escape thành công, giữ token ở chế độ literal đến ranh giới; không đổi lại `w` thành dấu khi thêm chữ. `mix → mĩ`, `mixx → mix`; `too → tô`, `tooo → too`. Gõ một từ Việt hợp lệ phải được ưu tiên, không dùng danh sách tiếng Anh để tự đảo `mĩ` về `mix`.

### D. Gõ tắt

Mở từ điển → thêm alias `tphcm`, expansion `thành phố hồ chí minh` → lưu → quay lại ô nhập → gõ `tphcm` rồi Space → ra `thành phố hồ chí minh ` với đúng một Space. Không bung khi alias chỉ là đoạn giữa URL/từ dài. Thử tắt checkbox ở Home: cả hai checkbox đồng bộ và gõ `tphcm ` giữ nguyên.

### E. Phát âm

Cấu hình provider → test bằng câu mẫu → bật Đọc sau phím Space → gõ `vieetj` và Space → khi commit thành công, phát âm “việt”. Với macro `tphcm`, đọc cả cụm sau mở rộng một lần. Không đọc từng raw key, không đọc lại khi Windows gửi callback trùng, không chặn quá trình gõ trong lúc chờ mạng.

### F. Hồ sơ ứng dụng

Chọn một game trong danh sách → bật Loại trừ bộ gõ → lưu → chuyển sang game: không can thiệp phím và không hiện bar. Quay về Notepad: khôi phục cấu hình hiệu lực của Notepad. Profile terminal chỉ bật fallback đã thử; không đoán một cơ chế cho mọi terminal.

### G. Xóa và sửa

Gõ `tieengs` → `tiếng` → Backspace → `tiến`. Khi token vẫn còn được sở hữu, `tieeng` → `tiêng`, thêm `s` → `tiếng`. Sau khi đã nhấn Space, không ăn chữ `s` của từ kế tiếp để sửa ngược từ trước. Có thể Backspace xóa Space rồi sửa token trước chỉ khi adapter xác minh được range; nếu không, giữ xử lý native.

### H. Ô nhập khó tương thích

Chọn Soạn nổi từ tray → gõ tiếng Việt trong cửa sổ riêng → Sao chép Unicode → người dùng dán vào ứng dụng đích. Nếu ô đích không cho paste hoặc không hỗ trợ Unicode, phải báo giới hạn, không khẳng định có thể vượt qua. Chèn tự động chỉ được bật cho profile và tình huống có target hợp lệ.

### I. Chuyển bảng mã

Mở Cài đặt → Chuyển bảng mã → dán văn bản nguồn → chọn bảng mã thật → xem kết quả → Sao chép. File xuất TCVN3/VNI Windows phải dùng encoding bytes tương ứng; không chỉ thay glyph rồi gọi UTF-8 là bảng mã cũ.

### J. Cài đặt và sử dụng hằng ngày

Chạy Setup → đọc vị trí cài và tùy chọn startup → cài → mở hướng dẫn kích hoạt bộ gõ → chọn bộ gõ trong Windows → gõ thử → đóng Home về tray. Nâng cấp giữ nguyên từ điển. Gỡ cài đặt cho phép giữ dữ liệu; muốn xóa cần một lựa chọn riêng có nội dung rõ ràng.

## 6. Kiến trúc Windows và cách code

### 6.1 Những thành phần phải có

| Thành phần build | Trách nhiệm | Không làm |
|---|---|---|
| `bgtv_core` static library | Token, Telex/VNI, dấu, escape, semantic rebase, macro lookup snapshot | Không HWND, COM, HTTP, SQLite hay SendInput |
| `bogotiengviet.exe` x64 | UI, tray, single instance, profile resolver, SQLite broker, snapshot, overlay phù hợp, TTS worker | Không thay mọi app bằng một editor nội bộ |
| `x64/bgtv_tsf.dll` | TSF COM TIP cho app x64, context/range, edit session, composition | Không gọi mạng/SQL theo từng phím |
| `x86/bgtv_tsf.dll` | Cùng source, build x86 cho app 32 bit | Không giả định DLL x64 nạp được vào app x86 |
| `bgtv_compat` module | Adapter hook được bật rõ theo profile, self-injection guard, bounded state | Không hoạt động đồng thời với TSF trên cùng context |
| `bgtv_register.exe` x64/x86 | Đăng ký/gỡ đúng COM/TIP của sản phẩm, trả mã lỗi | Không đăng ký GUID của phần mềm tham khảo |
| `bgtv_tests` | Golden tests, property tests, integration harness | Không hardcode output theo từng chuỗi test |

Microsoft mô tả TSF text service là COM in-process server; Windows nạp DLL vào tiến trình dùng text service. Vì vậy một EXE giao diện không thể thay thế việc triển khai TIP. Kiến trúc DLL phải khớp kiến trúc ứng dụng đích. [S1][S2][S3]

```mermaid
flowchart TD
    A["Ứng dụng đang nhập"] --> B["Một adapter sở hữu context"]
    B --> C["Core C++ và snapshot RAM"]
    C --> D["Đề nghị sửa range"]
    D --> E["Adapter xác minh và áp dụng"]
    E --> F["Sự kiện commit đã xác nhận"]
    G["EXE: UI, SQLite, cấu hình"] --> C
    F --> H["Gợi ý và hàng đợi phát âm"]
```

Đây là sơ đồ logic. Mũi tên EXE → core thể hiện phân phối snapshot qua IPC ngoài đường phím, không có nghĩa mỗi phím phải gọi sang EXE.

### 6.2 TSF adapter

Claude Code phải triển khai lifecycle COM và TSF thật, tối thiểu gồm class factory, `DllGetClassObject`, `DllCanUnloadNow`, đăng ký CLSID/profile/category, `ITfTextInputProcessorEx`, key event sink, thread focus/context sinks, composition sink và text/layout change sinks phù hợp.

- `OnTestKeyDown` chỉ quyết định có xử lý; không mutate token hay text.
- `OnKeyDown` thực hiện cùng decision trên generation còn hợp lệ, không xử lý hai lần.
- Mỗi context có session riêng; caret/range được giữ bằng đối tượng TSF hợp lệ và opaque ID, không chỉ bằng HWND.
- Yêu cầu quyền đọc/ghi bằng `ITfContext::RequestEditSession`. Xử lý cả HRESULT gọi hàm và kết quả session. `S_OK` nhận yêu cầu hoặc `TF_S_ASYNC` chưa phải bằng chứng chữ đã được thay. [S4]
- Trước sửa, kiểm tra focus epoch, selection, owned range, expected text/revision. Sau sửa thành công mới resolve `Applied`.
- Tại Space, ưu tiên consume và chèn chữ cuối + Space trong một thao tác được kiểm soát. Không vừa tự chèn Space vừa trả phím Space cho ứng dụng.
- Di chuyển caret, app chỉnh sửa, mất composition, focus change hoặc readonly context phải làm mất hiệu lực các kế hoạch đang chờ.
- Không gọi COM object apartment-affine từ thread worker tùy tiện; không giữ edit cookie để dùng sau session.
- Nếu bị từ chối write lock, không retry mù bằng SendInput/clipboard; nhường phím hoặc thông báo trạng thái tương thích tùy tình huống.
- Context password/disabled/empty/read-only cần được tôn trọng. InputScope password chỉ là hint, không phải kiểm chứng đầy đủ; không đọc surrounding text quá phạm vi cần thiết.

Một ứng dụng có thể có nhiều ô nhập khác khả năng trong cùng process; không chọn route chỉ dựa vào tên `.exe`. TIP nạp trong app container còn chịu giới hạn của container. Broker/snapshot không phải lý do nới ACL rộng hoặc vượt giới hạn hệ thống. Nếu IPC/snapshot tùy biến không được phép, core cần tiếp tục tối thiểu bằng cấu hình đóng gói hoặc tắt phần phụ thuộc và hiển thị trạng thái đúng. [S3]

### 6.3 Hook tương thích

Hook không phải phương án bao trùm mặc định. Chỉ bật khi profile cho phép và route TSF đã bị loại trừ trên chính context đó.

- Dùng `WH_KEYBOARD_LL` trên thread riêng có message loop.
- Callback phải rất ngắn; xử lý bounded decision/state, không disk, network, âm thanh, SQLite hoặc UI Automation scan.
- Các event do chính ứng dụng inject được gắn marker ổn định trong `dwExtraInfo`; bỏ qua marker của mình để tránh vòng lặp. Event injected từ nơi khác không được tự nhận là phím thật của người dùng.
- `SendInput` trả số event đã đưa vào input stream, không xác nhận target đã hiển thị text. Đặt trạng thái `SubmittedUnverified`, không gọi nó là `Applied`. [S5]
- Khi không thể xác minh caret/text, shadow token chỉ có giá trị trong phiên gõ liên tục ngắn; không reopen từ cũ, không sửa vùng sau click/paste/focus đổi.
- Delay theo profile là heuristic có đơn vị, không là “Chrome ACK”. Bảo đảm queue có hạn và hủy khi generation đổi.
- Không bỏ key-up hoặc sửa trạng thái modifier gây kẹt phím. Shortcut Ctrl/Alt/Win, AltGr, repeat và keyboard layout có test riêng.
- Khi UIPI chặn input sang ứng dụng có quyền cao hơn, báo giới hạn. Không mặc định chạy toàn bộ bộ gõ bằng Administrator. [S5]

Fallback một phần có thể thất bại sau khi đã chèn/xóa một số ký tự. Khi đó không tự phát lại nguyên batch vì có thể nhân đôi text; reset shadow, báo lỗi chẩn đoán không chứa nội dung. Có bài test partial failure và rapid typing riêng.

### 6.4 Quyền sở hữu đường nhập

`InputCoordinator` giữ một lease cho focus context, có owner `TSF`, `Hook`, `Floating` hoặc `None`. Chuyển owner phải vô hiệu session cũ trước khi owner mới nhận phím. Event không được phân phối cho cả hai engine rồi chọn output sau.

Không dedupe phím vật lý bằng “hai phím giống nhau trong 10 ms” vì người dùng có thể thật sự gõ lặp. Chỉ dedupe callback/receipt bằng ID đã cấp cho cùng transaction; repeat thật có event ID mới.

### 6.5 State, threading và IPC

| Luồng/lớp | Công việc |
|---|---|
| UI main | Message loop, layout/paint, user commands, không chờ DB/HTTP |
| TSF host thread | Composition, core session, apply trong edit session |
| Hook thread | Decision bounded, forwarding/injection được điều phối |
| SQLite worker trong EXE | Connection riêng, transaction, CRUD, migrations, build snapshot |
| IPC worker | Nhận command, publish snapshot/capabilities; xác thực process/session phù hợp |
| Speech worker | Provider/network, decode WAV, audio queue, cancel |

Thông điệp IPC versioned, giới hạn kích thước, định dạng cố định UTF-8 hoặc binary có length; không truyền raw pointer/COM pointer qua process. Named pipe dùng ACL gắn user/session, có timeout, cancellation và xác thực nguồn. Không lấy arbitrary path từ message để nạp DLL. IPC chứa phần cấu hình tối thiểu; API key không đi vào TIP.

Snapshot macro và settings được xây xong rồi swap nguyên tử. Token chụp `config_generation`; khi có config mới giữa token, dùng chính sách commit/reset ở ranh giới, không đọc nửa cũ nửa mới. Giữ snapshot cũ còn được session tham chiếu đến khi dùng xong. Với immutable data, tránh global mutex bao quanh toàn bộ xử lý phím.

Single instance theo user/session bằng named mutex + IPC activation. Lần mở EXE thứ hai đưa Home của instance hiện tại lên trước, không cài hook thứ hai.

### 6.6 Hợp đồng prepare/apply/resolve

Xem `contracts/input_engine.hpp`. Một sự kiện tạo một `EditPlan` với `plan_id`, context stamp, expected text và replacement NFC. Adapter xác minh trước viết; receipt chứa observed state sau viết.

| Receipt | Ý nghĩa | Hiệu ứng được phép |
|---|---|---|
| `Applied` | Edit/commit đã thực hiện hợp lệ và đủ xác minh | Advance owned state; có thể tạo confirmed commit |
| `StateOnly` | Reset/bypass không có edit tài liệu | Chỉ cập nhật local state; không phát TTS |
| `SubmittedUnverified` | Đã gửi thao tác nhưng không xác nhận target | Chỉ shadow bounded; không TTS hoặc reopen |
| `RejectedStaleContext` | Focus/range/revision cũ | Bỏ plan; không sửa range |
| `Failed` | Không thực hiện thành công | Reset/recover theo adapter, không replay mù |

`resolve()` trả `ResolveResult`. TTS chỉ nhận `confirmed_commit` hợp lệ, không lấy trực tiếp `EditPlan::commit` trước khi apply. Callback trùng không tạo hiệu ứng hai lần. Receipt của plan cũ không được xóa pending plan mới. Plan ID không được tái sử dụng sau reset.

## 7. Thiết kế lõi nhập tiếng Việt

Hợp đồng chi tiết và ca thử nằm trong `spec/engine_contract.md`, `spec/advanced_rules.md` và `tests/golden_cases.json`. Các nguyên tắc sau là điều kiện bắt buộc của implementation.

### 7.1 Bộ đệm phím và mô hình chữ

Trong một token gõ nối tiếp, giữ raw events và dựng lại đầu ra từ đầu. Nhưng cần thêm `semantic_seed`, ý định thanh/hình dạng chữ, state escape và range ownership. Sau Backspace hoặc sửa text đang sở hữu, rebase từ chữ hiển thị; không cố dùng raw events cũ để suy ra thao tác xóa.

Giới hạn mỗi token đề xuất 256 raw events/64 grapheme; vượt giới hạn thì commit an toàn và chuyển literal đến ranh giới, không cắt bỏ nội dung. UTF-32 trong core là đơn vị scalar, chưa phải grapheme; ở Windows adapter phải chuyển UTF-16 đúng surrogate. Chuẩn hóa NFC trên output owned range, không chuẩn hóa cả tài liệu bên ngoài. [S11][S12]

### 7.2 Pipeline logic

1. Kiểm tra chế độ, context nhạy cảm/readonly, event của chính mình và shortcut cần pass-through.
2. Chọn session/adapter duy nhất, xác thực generation và selection.
3. Phân loại Text, Backspace, Boundary, Navigation, Paste, Focus/Selection change.
4. Với text: replay raw hiện tại + semantic seed, tách onset/nucleus/coda, áp shape/tone/escape theo bảng dữ liệu.
5. Với boundary: xét macro raw alias theo scope; nếu không có macro mới xét restore-invalid, case policy và NFC.
6. Tạo plan; adapter thực hiện hoặc từ chối.
7. Resolve; cập nhật gợi ý/commit/TTS chỉ theo mức xác nhận cho phép.

Không tạo hàm dùng regex thay thế mọi `aa`, `ee`, `os` trên cả ô nhập. Không dùng heuristic nguyên âm cuối làm luật đặt dấu tổng quát. Các nhóm `qu`, `gi`, `iê`, `uô`, `ươ`, `uyê`, âm tiết đóng/mở và hai cách đặt dấu cần bảng dữ liệu và corpus rõ ràng.

### 7.3 Kiểm tra chính tả và ưu tiên tiếng Việt

Validator trả VALID, VALID_PREFIX, INVALID hoặc UNKNOWN. Một tên riêng không nằm trong danh sách từ vựng không tự động là INVALID. Khi đang gõ, cho phép prefix hợp lệ; chỉ xét restore-invalid tại commit. Tắt spell filter phải có tác dụng thật. Không gọi AI để đoán dấu trên đường phím.

“Ưu tiên tiếng Việt” được kiểm chứng bằng `mix → mĩ`, `too → tô`. Người dùng có đường escape rõ ràng hoặc chuyển Anh. Đây là hành vi sản phẩm, không quảng cáo là phát hiện đúng mọi tiếng Anh/tiếng Việt tự động.

### 7.4 Bảng phím chính

| Chữ/dấu | Telex | VNI |
|---|---|---|
| â / ê / ô | aa / ee / oo | a6 / e6 / o6 |
| ă / ơ / ư | aw / ow / uw | a8 / o7 / u7 |
| đ | dd | d9 |
| sắc / huyền / hỏi / ngã / nặng | s / f / r / x / j | 1 / 2 / 3 / 4 / 5 |
| xóa dấu thanh theo quy ước sản phẩm | z | 0 |

`z`/`0` trong đặc tả chỉ bỏ thanh, giữ mũ/móc/trăng/đ. Đây là quyết định riêng cần test, không suy rộng từ mọi bộ gõ khác. “Dấu trước hoặc sau” là trước/sau các ký tự còn lại khi đã có nguyên âm, không cam kết `s` đứng trước cả âm tiết sẽ tự biến thành dấu sắc sau này.

### 7.5 Macro, Undo và case

Tra raw alias để hỗ trợ alias chứa phím dấu hoặc số, nhưng chỉ expand tại boundary được chọn. Macro theo app thắng macro global cùng key. Giá trị lưu giữ nguyên case mặc định: `vn → Việt Nam`, không tự biến thành `việt nam`.

Option thích nghi case nếu bật: alias all-uppercase → viết hoa toàn bộ expansion; alias Title Case → viết hoa chữ đầu expansion; alias lowercase → vẫn giữ nội dung lưu, trừ khi user chọn chính sách khác. Auto-cap sentence không được hạ chữ hoa trong tên riêng.

Undo expansion phải là một thao tác có checkpoint và verified range. Mặc định Backspace vẫn xóa ký tự hiển thị như bình thường; cung cấp lệnh Hoàn tác gõ tắt/shortcut riêng hoặc tích hợp native undo khi adapter hỗ trợ. Nếu có tùy chọn Backspace ngay sau macro để phục hồi alias, phải ghi rõ và mặc định tắt để không bất ngờ; không áp trên hook unverified. Không thay hành vi Ctrl+Z toàn tài liệu bằng lịch sử riêng của bộ gõ.

## 8. SQLite, lưu cấu hình và từ điển

### 8.1 Đường dẫn và trách nhiệm

- Binary: thư mục cài trong Program Files theo installer.
- Dữ liệu user: `%LOCALAPPDATA%\BoGoTiengViet\data\bogotiengviet.db`.
- Backup: `%LOCALAPPDATA%\BoGoTiengViet\backups\` hoặc nơi người dùng chọn.
- Log chẩn đoán: thư mục `logs`, xoay vòng giới hạn kích thước, không raw typing.
- Secret: thư mục `secrets`, dữ liệu DPAPI theo user; DB chỉ giữ credential reference.

Database broker trong EXE là writer duy nhất. TIP không mở DB theo từng phím; lookup dùng hash/trie snapshot RAM. UI submit command bất đồng bộ; save thành công mới tăng generation và publish. Khi DB busy/hỏng, giữ snapshot đọc được và báo lỗi, không xóa rồi tạo database rỗng âm thầm.

### 8.2 Các bảng

| Bảng | Nội dung |
|---|---|
| `macro_entries` | Alias, key chuẩn hóa, expansion, scope, trigger, case policy, revision |
| `app_profiles` | Match app, override, loại trừ, adapter, delay và notes |
| `app_settings` | Cấu hình typed/validated được serialize thành JSON |
| `speech_providers` | Endpoint, giọng, tốc độ, reference secret; không có khóa plaintext |
| `lesson_progress` | Thống kê các bài luyện do người dùng chủ động thực hiện |
| `config_generation` | Version snapshot để invalidation nhất quán |
| `schema_migrations` | Phiên bản schema và thời điểm migrate |

`database/schema.sql` là bootstrap 0 → 1, không chạy nguyên file mỗi lần mở app. Mỗi migration sau có version và transaction riêng. Không seed lại ba macro mẫu khi người dùng đã xóa chúng.

### 8.3 Quy tắc chuẩn hóa và truy vấn

Tính `alias_key` ở lớp C++ bằng NFC và bảng case fold tiếng Việt/ASCII nhất quán, không bỏ dấu. Hai chuỗi tương đương canonically phải ra một key. Không dùng locale máy để thay đổi semantics alias. Tùy chọn case-sensitive kiểm tra alias gốc sau lookup; trong một scope vẫn chỉ cho một alias canonical để tránh xung đột mơ hồ.

SQLite NOCASE tích hợp chỉ xử lý case ASCII, vì vậy không dùng nó làm chuẩn so sánh tiếng Việt. Dùng `COLLATE BINARY` với key đã chuẩn hóa. [S6]

Unique global và unique scoped phải có index riêng, vì NULL profile không được bảo vệ bằng cách nghĩ đơn giản về unique composite. SQL dùng prepared statements/bind; không nối alias/expansion vào câu SQL. Kiểm tra không có NUL, UTF-8 hỏng, control characters ngoài nội dung multiline được phép.

### 8.4 Độ bền và sao lưu

- Bật `foreign_keys` cho mọi connection; writer dùng timeout bounded ngoài đường phím.
- SQLite phải pin phiên bản stable có bản vá WAL-reset: 3.51.3 trở lên hoặc backport chính thức đã xác minh; ghi checksum/giấy phép vào dependency manifest. Không dùng `latest` không khóa. [S7]
- WAL chỉ cho DB ở ổ cục bộ; không mở cùng DB qua ổ mạng. Serialize writer/checkpoint. `synchronous=FULL` ưu tiên độ bền vì đây không phải DB ghi từng phím. [S7]
- Backup live dùng `sqlite3_backup_*` hoặc cơ chế SQLite được kiểm chứng; không copy riêng `.db` đang dùng WAL. [S8]
- Restore: đóng connections, xác minh header/version/integrity/foreign keys và giới hạn size; giữ backup DB cũ; atomic replace; mở lại và build snapshot.
- Migration thất bại: rollback, giữ nguyên dữ liệu, báo lỗi đọc được; không tự tiếp tục với schema nửa vời.

File backup cấu hình không chứa API key theo mặc định; raw typing và audio cache không thuộc backup. Có thể thêm export JSON để người dùng đổi máy hoặc chỉnh tay có kiểm tra.

## 9. Tích hợp giọng nói

### 9.1 Ngữ nghĩa chính xác

Đây là **text-to-speech**, không là thu âm hay nhận dạng giọng nói. Khi checkbox bật và một từ/cụm được commit bằng Space, gửi **text cuối cùng** sau tone/macro/case/NFC đến hàng đợi. `tphcm` phải đọc expansion; một Space lặp khi token rỗng không phát âm gì. Enter/Tab/dấu câu không đọc mặc định.

Nếu vừa commit dấu câu rồi nhấn Space ngay sau, có thể đọc token gần nhất đã xác minh: `xin,` rồi Space đọc “xin”, không đọc dấu phẩy. Giữ một pending speech candidate có generation cho tình huống này, chỉ phát sau Space được xác nhận; clear khi đã đọc, có text mới, đổi focus/caret, paste hoặc đổi chế độ. Không vì hỗ trợ dấu câu mà phát TTS ngay ở dấu phẩy hay giữ lịch sử cả câu.

Mỗi commit được xác nhận có ID duy nhất trong broker; thêm session nonce trong request HTTP. Deduplicate cùng ID, không deduplicate những từ giống nhau mà người dùng thực sự gõ hai lần. Khi tắt speech/đổi provider/thoát app, cancel generation để callback cũ không phát audio muộn.

### 9.2 Hai provider

**SAPI:** liệt kê giọng đã cài và chọn giọng có locale tiếng Việt. Không khẳng định máy nào cũng có giọng Việt. Không có giọng thì hiển thị “Chưa có giọng tiếng Việt phù hợp”; không tự đọc bằng giọng tiếng Anh rồi gọi là thành công. Chạy SAPI trên worker COM phù hợp, dùng gọi bất đồng bộ và hủy queue có kiểm soát. [S9]

**HTTP gateway v1:** `contracts/speech_gateway.openapi.yaml` định nghĩa protocol riêng của sản phẩm. Đây không phải tuyên bố mọi dịch vụ TTS bên ngoài nhận cùng JSON. Mỗi nhà cung cấp khác cần adapter hoặc gateway chuyển đổi request/response theo tài liệu của họ. Tên nhà cung cấp, model, giá và API cụ thể không được đoán khi người dùng chưa chọn.

Request mẫu tới endpoint người dùng cấu hình:

```json
{
  "request_id": "session-nonce:commit-128",
  "text": "thành phố hồ chí minh",
  "language": "vi-VN",
  "voice": "configured-voice-id",
  "speed": 1.0,
  "format": "wav_pcm16"
}
```

Header `Authorization: Bearer <secret>` nếu gateway dùng bearer. Không lưu toàn bộ header trong log. Response contract ban đầu là WAV PCM16 mono/stereo, 8–48 kHz, tối đa 10 MiB; kiểm tra header/size/format trước khi phát. HTTP 200 chứa HTML lỗi không phải audio thành công. Các provider dùng MP3 hoặc JSON/base64 cần decoder/adapter rõ, không đổi MIME để giả nhận WAV.

### 9.3 UI và xử lý bất đồng bộ

Ô endpoint, key masked, voice ID hoặc list giọng nếu provider hỗ trợ, locale, tốc độ, âm lượng; Lưu, Kiểm tra, Đọc thử, Dừng. Key có nút hiện tạm thời khi người dùng chủ động. URL https mặc định; localhost HTTP chỉ dùng cho gateway nội bộ/test khi bật rõ.

Queue đề xuất tối đa 12 mục chờ, một audio đang phát. Khi gõ nhanh hơn tốc độ đọc, giữ audio hiện tại và bỏ mục chờ cũ nhất để tránh đọc trễ hàng phút; hiển thị số mục bỏ qua trong chẩn đoán. Đây là policy phải ghi trong Help, có thể cho đổi sau. Cache RAM bounded (ví dụ 32 MiB), key gồm text+provider+voice+speed; không lưu audio xuống disk mặc định.

Network timeout/retry xảy ra trên worker: connect khoảng 3 giây, tổng request khoảng 10 giây; retry tối đa một lần với lỗi tạm thời và cùng request ID; không retry 401. Error có mã NETWORK_TIMEOUT, UNAUTHORIZED, RATE_LIMITED, INVALID_AUDIO, VOICE_UNAVAILABLE; Home chỉ hiển thị trạng thái ngắn và lối tới cấu hình, không bật popup trên từng từ.

WinHTTP là lựa chọn HTTP native cho gateway có request rõ và không cần cookie trình duyệt; dùng API async/worker, xác minh TLS, không bỏ qua chứng chỉ lỗi. Khóa lưu qua DPAPI theo current user, không dùng cờ bảo vệ theo máy làm mặc định. [S10][S13]

Không phát hoặc gửi text từ password/secure/disabled context, từ clipboard/paste hay toàn bộ tài liệu. Người dùng bật checkbox và chọn provider trước khi có request chứa nội dung từ họ đang gõ. Khi chỉ có `SubmittedUnverified` từ fallback, không tự đọc như thể commit đã xác nhận; trạng thái này phải được thể hiện trong hỗ trợ profile.

## 10. Thanh gợi ý và chế độ clipboard

### 10.1 Vị trí và tuổi thọ bar

TSF adapter lấy bounding rect của caret/range bằng `ITfContextView::GetTextExt` trong read edit session hợp lệ. Rect phải có diện tích phù hợp và gắn đúng generation; `TS_E_NOLAYOUT`, minimized, clipped hoặc rect zero thì ẩn/chờ layout, không đặt ở góc màn hình. [S14]

Bar là popup/tool window không activate: ví dụ `WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW`, `WM_MOUSEACTIVATE` trả hành vi không giành focus. Tính theo monitor hiện chứa caret, DPI và work area; ưu tiên cách caret 6–8 DIP phía trên, nếu thiếu chỗ đặt dưới. Không đè caret hoặc đi ra ngoài màn hình; kiểm tra touch keyboard và fullscreen.

Tooltip bổ sung phím tiếp theo, không chứa thông tin gõ của từ trước. UI render chỉ nhận dữ liệu suggestion tối thiểu. Hide ngay khi user đổi cửa sổ, khóa máy, nhấn Escape, tắt teacher hoặc token escaped. Click chip nếu có phải gửi command kèm plan/context generation rồi xác minh lại; không dùng tọa độ cũ để chèn.

Fallback caret có thể dùng GetGUIThreadInfo/caret của control hoặc UI Automation worker khi hợp lệ. Không polling toàn desktop mỗi phím. Khi không có caret đáng tin, cho người dùng chọn bar cố định cạnh cửa sổ soạn nổi; không vẽ lên vị trí đoán rồi gọi là theo caret.

### 10.2 Clipboard và cửa sổ soạn nổi

“Gõ được ở bất kỳ clipboard nào” được cụ thể hóa thành: bộ gõ hỗ trợ nhập vào các ô tương thích, có công cụ Unicode clipboard và cửa sổ soạn riêng để Copy/Paste khi ứng dụng đích khó xử lý. Clipboard là vùng trao đổi dữ liệu, không phải một loại ô nhập.

Mặc định không dùng clipboard trên từng phím. Soạn nổi dùng native text control và cùng core/TSF được điều phối, có Copy Unicode, Xóa và Chèn vào ứng dụng trước đó khi khả năng cho phép. Copy ghi `CF_UNICODETEXT` đúng ownership và null terminator; thất bại OpenClipboard cần retry bounded trên worker/message task, không block hook.

Clipboard output opt-in thay clipboard là hành vi phải mô tả trong UI. Không tuyên bố giữ nguyên mọi format ảnh/file/HTML/delayed rendering nếu chỉ backup được text. Khi tự paste, target phải còn đúng focus epoch; không gửi Ctrl+V vào cửa sổ khác sau Alt+Tab. Không phục hồi clipboard ngay theo timer giả định target đã đọc xong. Phương án cơ bản là giữ text mới trên clipboard; phục hồi tự động chỉ dùng khi có cơ chế nhận biết và kiểm thử phù hợp.

### 10.3 Chuyển mã

Module riêng `TextConverter`, không trộn với key mapper. Unicode normalize cần bảng/implementation có kiểm chứng; TCVN3 và VNI Windows cần dữ liệu ánh xạ hai chiều, bảng ví dụ, test round-trip trên tập ký tự có ánh xạ. Ký tự không biểu diễn được phải báo thay vì âm thầm mất. Import file theo encoding đã chọn; BOM được xử lý rõ. Nguồn/đích giống nhau không được hủy text.

## 11. Chạy nhẹ, vòng đời ứng dụng và dữ liệu

### 11.1 Cách đạt mục tiêu nhẹ

- Cùng một core static link vào từng binary cần dùng; không chạy interpreter hay web engine.
- UI chỉ tạo resource khi mở, invalidate vùng thay đổi; cache text format/brush và giải phóng render target khi đóng giao diện nếu phù hợp.
- Khi thu về tray, dừng animation/timer của Home, không scan danh sách process liên tục.
- Core chỉ giữ current token và một checkpoint gần nhất có giới hạn; không giữ văn bản toàn cửa sổ.
- Dictionary snapshot compact, lookup O(độ dài alias) hoặc hash tương đương; không compile regex/mở DB mỗi phím.
- Audio/network lazy initialization khi người dùng bật speech, giới hạn queue/cache; offline typing không chờ provider.
- Dùng RAII/ComPtr cho tài nguyên, bounded allocations và xử lý HRESULT. Không tạo thread cho từng phím/từng từ.

### 11.2 Ngân sách hiệu năng đề xuất — cần đo, chưa phải số đã đạt

| Thước đo | Mục tiêu thiết kế ban đầu | Cách nghiệm thu |
|---|---|---|
| CPU idle, tray, speech tắt | Trung bình dưới 0,3% toàn CPU trong 60 giây | Ghi hardware/OS/build, không chỉ ảnh Task Manager tức thời |
| RAM private EXE khi tray | Khoảng ≤ 40 MiB với 10.000 macro mẫu | Báo private bytes riêng, không nhập nhằng working set |
| RAM khi Home mở | Khoảng ≤ 100 MiB | Có DPI và kích thước cửa sổ trong report |
| Increment TIP | Mục tiêu ≤ 8 MiB mỗi process dùng | So sánh cùng process trước/sau activation |
| Core xử lý phím | p95 ≤ 0,2 ms, p99 ≤ 1 ms | Release build, corpus, đo riêng khỏi adapter/network |
| Phím → text trong control test | p95 khoảng ≤ 16 ms trên máy tham chiếu | Đo harness thực, không suy ra từ core timing |
| Mở Home | Warm ≤ 0,7 s; cold khoảng ≤ 1,5 s | Ít nhất 10 lần, báo median/p95 |
| Bộ cài | Mục tiêu dưới 50 MiB, không kèm voice model | Báo size thật của artifact Release |

Máy tham chiếu: Windows 11 x64, CPU 4 core trở lên, 8 GB RAM, SSD; report phải nêu model thực tế. Khi vượt ngân sách, đo nguyên nhân và tối ưu; không hạ chất lượng text để đạt số. Đây là mục tiêu dự án, không phải số liệu benchmark của phần mềm đã tồn tại.

### 11.3 Bật/tắt, thoát và broker crash

Tạo RuntimeController dùng trạng thái enabled + generation chung của chính sản phẩm; có thể dùng compartment TSF toàn cục với GUID riêng cho tín hiệu nhỏ và named pipe cho phần dữ liệu lớn. Microsoft mô tả global compartment chia sẻ dữ liệu qua process, có notification sink khi thay đổi. Không coi nó là nơi lưu secret hay ranh giới bảo mật. [S15]

Nút X chỉ thu về tray. **Thoát hoàn toàn** phải: ngừng nhận session mới → chốt/nhường composition hợp lệ → phát disabled generation → tắt hook/overlay → hủy speech → flush thay đổi DB → đóng broker. TIP DLL có thể còn được Windows giữ trong process; nó phải chuyển pass-through, không cố unload từ thread đang chạy.

Broker crash hoặc mất kênh điều khiển không được treo app đích. Thiết kế trạng thái fail-open về nhập trực tiếp: hoàn tất phần đã hiển thị nếu hợp lệ, clear pending, không sửa tiếp bằng snapshot mơ hồ. Khả năng tiếp tục core tối thiểu trong app container chỉ được bật khi vẫn kiểm chứng được tín hiệu master/ownership; nếu không, nhường input và báo hạn chế. Không tự gọi launcher trong DllMain.

Global compartment enabled/generation có thể giữ giá trị cũ sau khi broker chết, nên không dùng nó làm bằng chứng broker còn sống. Theo dõi pipe disconnect/process termination hoặc lease có hạn trên worker ngoài đường phím; session chỉ hoạt động khi liveness còn hợp lệ. Khi kênh mất hoặc lease hết hạn, invalidation và pass-through. Tránh heartbeat nhanh/polling trên từng phím; chọn chu kỳ/timeout có giới hạn và kiểm thử crash trong lúc gõ. Nhánh AppContainer không có kênh liveness cũng không được tiếp tục chỉ vì đọc được một giá trị enabled cũ.

Không cần Windows Service chạy LocalSystem. Startup, nếu người dùng bật, chỉ chạy EXE với `--background` theo user. Không ghi log phím thường nhật; có log mã lỗi, generation và timing không chứa text, có giới hạn size/retention.

## 12. Cấu trúc repository cần Claude Code tạo

| Đường dẫn | Nội dung |
|---|---|
| `CMakeLists.txt`, `CMakePresets.json` | Target, options, x64/Win32 configs, tests |
| `src/core/` | TokenState, parser, tone placer, Telex/VNI, escape, semantic edit |
| `src/core/data/` | Bảng chữ, vần, rules có version và nguồn/license |
| `src/platform/windows/tsf/` | COM TIP, range ownership, edit sessions, sinks, registration |
| `src/platform/windows/compat/` | Hook adapter, SendInput, context invalidation |
| `src/platform/windows/clipboard/` | Unicode clipboard, composer insertion policy |
| `src/ui/` | MainWindow, navigation, 6 pages, controls, Direct2D/DirectWrite |
| `src/ui/overlay/` | Teacher bar, placement, tooltip, generation guard |
| `src/storage/` | SQLite connection, repositories, migration, snapshots, backup |
| `src/profiles/` | App identity, precedence, settings resolver |
| `src/speech/` | Queue, SAPI, HTTP gateway, WAV validation/playback, secrets |
| `src/converter/` | NFC/NFD, TCVN3, VNI Windows |
| `src/runtime/` | Single instance, IPC, tray, startup, lifecycle |
| `resources/` | `.rc`, icon, manifest, locale strings, lesson data |
| `tests/core/`, `tests/pipeline/` | Golden runner và property tests |
| `tests/windows/` | Native edit harness, focus/caret/adapter tests |
| `tests/fixtures/` | Macro import, audio response, Unicode/encoding fixtures |
| `installer/` | Inno Setup source, registration helper, packaging scripts |
| `docs/` | Build, usage, decisions, compatibility, measured test report |

Các header đi kèm là hợp đồng tham khảo, không ép dùng inheritance cho mọi lớp. Có thể chọn free functions/value types để giảm overhead, miễn invariant giữ nguyên. Đổi public contract phải sửa test và tài liệu cùng commit.

`bogotiengviet.exe` đặt manifest `asInvoker` và PerMonitorV2 phù hợp. Runtime worker state không nằm trong `WndProc` thành một khối dài. UI đọc AppState, phát Command; service trả Result/Event rồi cập nhật state. Không cho view tự ghi SQLite bằng query riêng.

### 12.1 Build và dependency

Khóa compiler/toolset, Windows SDK, CMake, SQLite và thư viện Unicode/JSON/test đã chọn trong tài liệu build. SQLite có thể dùng amalgamation source có checksum và giấy phép; không tải code không xác minh trong bước build mỗi lần. Các dependency chỉ cho test không được copy vào installer runtime.

Ví dụ lệnh sau khi Claude Code đã tạo target và chọn generator có trên máy:

```powershell
cmake -S . -B build/x64 -G "Visual Studio 17 2022" -A x64
cmake --build build/x64 --config Release
ctest --test-dir build/x64 -C Release --output-on-failure
cmake -S . -B build/x86 -G "Visual Studio 17 2022" -A Win32
cmake --build build/x86 --config Release --target bgtv_tsf bgtv_register
```

Tên generator là ví dụ cho máy có VS 2022; kiểm tra toolchain thực trước khi dùng. Nếu dùng Ninja, chạy trong môi trường compiler đúng architecture. Không đổi kiến trúc trong cùng build directory. Link thư viện hệ thống đúng target (ví dụ d2d1/dwrite/user32/ole32 cho UI, msctf cho TIP, winhttp/crypt32 cho speech/secret khi cần). Không link mọi thư viện vào core.

Release artifact gồm EXE, hai TIP DLL, registration helper, resource/config mặc định, notices, README sử dụng và Setup. Không chỉ bàn giao source hoặc ảnh UI rồi báo đã có phần mềm cài được.

## 13. Kế hoạch thực hiện theo giai đoạn

### G0 — Khởi tạo, quyết định và corpus

Đọc toàn bộ handoff; tạo repo và `DECISIONS.md`; kiểm tra môi trường build; chuẩn hóa tên config giữa các file; tạo golden runner đọc JSON nhưng test phải fail nếu chưa có implementation. Không dùng hàm trả cố định expected để làm xanh test. Chọn bảng dữ liệu vần/Unicode có nguồn và phiên bản. Đầu ra: skeleton build được, một native test window tối thiểu và manifest dependency.

### G1 — Core Telex/VNI hoàn chỉnh

Thực hiện Unicode, tokenizer, tone/shape intent, bảng âm tiết, early/late tone, two styles, escape literal, grapheme Backspace/rebase và invalidation. Chạy core cases, thêm corpus thực tế, fuzz/property tests; chưa cần làm Home đẹp. Đầu ra: static lib + test report thật.

### G2 — TSF và kiểm tra input thật

COM/TIP x64/x86, registration/unregister, input route coordinator, context/range/edit session, safe Space commit. Kiểm tra Notepad, RichEdit harness và ít nhất app x86 trước khi thêm hook. Đầu ra: nhập tiếng Việt vào app ngoài được tái hiện, không double-engine trong ô thử.

### G3 — SQLite, macro, profiles và runtime

Migrations, CRUD, snapshot RAM, macro boundary/case/scope, profile inheritance, tray/single instance/global toggle/startup opt-in. Test restart giữ dữ liệu, IPC version mismatch và app switch. Đầu ra: phần mềm hằng ngày có từ điển và profile dùng được.

### G4 — UI theo ảnh và thanh học gõ

Dựng đúng sáu tab, toàn bộ hành động có state/service thật, ô RichEdit, bar non-activating, tooltip, DPI, keyboard accessibility, bài luyện. Test nhỏ cửa sổ, 2 monitor khác DPI, taskbar và caret gần mép. Đầu ra: ảnh chụp app Windows thực và checklist so với reference.

### G5 — TTS và công cụ clipboard

SAPI detection, HTTP gateway contract, secrets, queue/cancel/dedupe, audio validation và mocks cho 401/429/timeout; sau đó composer và converter. Test không gửi request khi speech tắt, API failure không ảnh hưởng gõ, macro phát đúng expansion. Đầu ra: provider dùng được khi có cấu hình/giọng hợp lệ, không fake test success.

### G6 — Tương thích theo app

Hook opt-in, self-injection, partial failure, route lease, fallback composer, profile preset có chứng cứ. Test browser/editor/terminal hiện dùng; ghi phiên bản cụ thể. Đầu ra: compatibility matrix, những ô chưa hỗ trợ có mô tả và fallback rõ.

### G7 — Hoàn thiện tùy chọn nâng cao

Theo `spec/advanced_rules.md`: Simple Telex, VIQR, Quick Telex, bracket/w shortcuts, uppercase protection, autocap, macro số, reopen và bảng mã. Mỗi nhóm có cờ capability + tests; chỉ enable khi đúng. Đầu ra: không còn control giả trong phạm vi tính năng công bố.

### G8 — Bộ cài và phát hành

Theo installer spec: x64 OS gate, hai DLL đúng bitness, quyền cài đặt, first-run activation, migration, upgrade giữ dữ liệu, uninstall, code signing khi có chứng thư, đo CPU/RAM/latency. Chạy clean VM và nâng cấp từ bản trước. Đầu ra: `BoGoTiengViet-Setup-1.0.0-x64.exe`, checksum, source, build instructions, report và known issues.

Không dừng ở G0 hay G4 nếu yêu cầu là hoàn thiện phần mềm. Nếu không có Windows/toolchain/chứng thư/endpoint thật, hoàn tất phần làm được, ghi đúng blocker và artifact thiếu; không giả rằng đã build, ký hay thử trên Windows.

## 14. Nghiệm thu và chiến lược kiểm thử

### 14.1 Ba lớp kiểm thử độc lập

1. **Core:** input events → text/state/suggestions, không cần Windows. Golden tests + property tests để bắt lỗi quy tắc.
2. **Pipeline:** config/macro/receipt/queue/ownership, dùng adapter có hành vi giả lập được kiểm soát, gồm stale/duplicate/partial failure.
3. **Windows integration:** nhập vào control/app thật, xác minh văn bản, selection, focus, UI và installer. Không thay lớp này bằng unit tests hay DOM prototype.

Các property quan trọng: output do engine sinh phải NFC; replay deterministic cùng config; reset không giữ từ app trước; focus generation khác không áp plan; pass-through không nhân đôi phím; macro expansion không bị engine parse lại; tắt speech không có request; cancel không phát audio muộn; bản snapshot mới không làm thay đổi token cũ giữa chừng.

### 14.2 Ma trận ứng dụng tối thiểu

| Nhóm | Ca cần kiểm tra |
|---|---|
| Native EDIT/RichEdit | Unicode, multi-line, selection, undo, clipboard, read-only |
| Notepad | Telex/VNI, gõ nhanh, dấu sớm/muộn, Backspace, đổi app |
| Chrome/Edge | input, textarea, contenteditable; omnibox; không dùng một kết quả thay tất cả |
| Firefox | Cùng các loại control, đặc biệt composition và sửa từ cũ |
| Word/Excel nếu có | Soạn thảo và ô nhập công thức/text; kiểm tra autocorrect của app |
| VS Code/editor | Text bình thường, code, shortcut, terminal tích hợp |
| Windows Terminal/PowerShell | Command line, paste, Ctrl shortcuts, input application khác nhau |
| App x86 | Xác nhận DLL x86 được nạp và không ảnh hưởng app x64 đang chạy |
| App elevated | Nêu route/giới hạn thực, không coi SendInput bị chặn là pass |
| Password/read-only | Không đọc/gửi/log text; không phá nhập native |
| Game/excluded app | Không hook biến đổi, không teacher, không TTS |
| Nhiều monitor/DPI | Caret, bar, tooltip, resize, minimize/restore |

Mỗi dòng có OS build, app version, route, ca chạy, expected/actual, pass/fail, ảnh/video khi cần. Khi chưa chạy, ghi **NOT RUN**, không ghi pass dựa trên tên ứng dụng.

### 14.3 Checklist nghiệm thu ngắn

- Home giống cấu trúc ảnh và tên không còn `02 · Thanh ngang`.
- EXE thật có tên `bogotiengviet.exe`; khởi động hai lần chỉ có một instance chính.
- Telex/VNI đúng golden corpus; `dowwnload`, `mixx`, `tooo` đúng yêu cầu.
- `tiếng` Backspace thành `tiến`; click đổi caret không sửa nhầm từ cũ.
- Gợi ý `o` hiện đủ công thức Telex/VNI ở đúng vị trí.
- `tphcm` + Space thành expansion với đúng một Space; dữ liệu tồn tại sau restart.
- Dictionary import/export round-trip và scope theo app đúng.
- TTS chỉ sau commit Space, đọc output cuối, tắt là không gửi mạng.
- Profile loại trừ thắng cài đặt khác; TSF và hook không nhận cùng phím.
- Clipboard không bị ghi mỗi phím khi dùng đường Unicode mặc định.
- Setup cài đúng hai bitness, nâng cấp giữ từ điển, uninstall gỡ thành phần riêng.
- Có report hiệu năng đo thật, không chỉ điền mục tiêu thành kết quả.

### 14.4 Những lỗi phải chặn phát hành

Mất/nhân đôi chữ, sửa sang app khác, đọc hoặc gửi text ở password field, crash ứng dụng đích, rò key vào DB/log, tự xóa từ điển khi migration lỗi, hook không nhường phím sau Exit, hoặc bộ cài gỡ đăng ký bộ gõ khác đều là blocker. Lỗi bố cục phụ có thể vào known issues nhưng phải không che điều khiển cần thiết.

## 15. Các quyết định còn tùy môi trường, không cần chặn việc bắt đầu

1. Nhà cung cấp TTS và giọng thực tế: triển khai SAPI + gateway contract trước; thêm adapter dịch vụ được người dùng chọn sau.
2. Chứng thư ký mã và publisher: dùng tên publisher thật được cung cấp, không tự invent chữ ký/độ tin cậy.
3. Toolchain cài trên máy: ghi phiên bản thực; điều chỉnh generator tương ứng.
4. Dataset từ vựng/luyện gõ: bắt đầu bằng tập câu do dự án tự viết; dữ liệu bên ngoài phải có license.
5. App cần ưu tiên: ma trận mặc định ở trên, thêm app thực tế khi user báo lỗi; không trì hoãn core/UI vì chưa có tất cả app.

## 16. Nguồn kỹ thuật đã đối chiếu

Các URL sau là nguồn cho ràng buộc API/nền tảng. Màu sắc, mặc định, queue size, ngân sách hiệu năng và chính sách sản phẩm trong SPEC là quyết định thiết kế của dự án.

- [S1] Microsoft — TSF Architecture: https://learn.microsoft.com/en-us/windows/win32/tsf/architecture
- [S2] Microsoft — TSF 64-bit considerations: https://learn.microsoft.com/en-us/windows/win32/tsf/64-bit-platform-considerations
- [S3] Microsoft — Custom IME requirements: https://learn.microsoft.com/en-us/windows/apps/develop/input/input-method-editor-requirements
- [S4] Microsoft — ITfContext::RequestEditSession: https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontext-requesteditsession
- [S5] Microsoft — SendInput: https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput
- [S6] SQLite — Collating sequences: https://www.sqlite.org/datatype3.html#collating_sequences
- [S7] SQLite — WAL, concurrency and WAL-reset fix: https://www.sqlite.org/wal.html
- [S8] SQLite — Online Backup API: https://www.sqlite.org/backup.html
- [S9] Microsoft — SAPI Simple TTS guide: https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ms717065(v=vs.85)
- [S10] Microsoft — About WinHTTP: https://learn.microsoft.com/en-us/windows/win32/winhttp/about-winhttp
- [S11] Unicode — Normalization UAX #15: https://www.unicode.org/reports/tr15/
- [S12] Unicode — Text segmentation UAX #29: https://www.unicode.org/reports/tr29/
- [S13] Microsoft — CryptProtectData: https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata
- [S14] Microsoft — ITfContextView::GetTextExt: https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontextview-gettextext
- [S15] Microsoft — TSF Compartments: https://learn.microsoft.com/en-us/windows/win32/tsf/compartments
- [S16] Inno Setup — PrivilegesRequired: https://jrsoftware.org/ishelp/topic_setup_privilegesrequired.htm
- [S17] UniKey — bảng phím Telex/VNI/VIQR trong manual: https://www.unikey.org/support/ukmanual.html

Manual UniKey được dùng cho bảng phím và thuật ngữ tham khảo; không dùng mô tả hệ điều hành/Unicode lịch sử trong manual cũ như ràng buộc Windows hiện tại. Các file nghiên cứu riêng có nguồn và ghi chú kỹ thuật bổ sung.
