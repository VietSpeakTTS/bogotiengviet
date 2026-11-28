# Quy tắc nâng cao — Bộ gõ tiếng Việt

**Mục đích:** giữ đầy đủ các tính năng đã thống nhất mà không để Claude Code tự đoán ý nghĩa của từng công tắc. Đây là hợp đồng để làm sau lõi Telex/VNI bắt buộc. Một mục chưa có implementation và kiểm thử phải hiển thị disabled, kèm “Chưa có trong bản này”; không tạo nút bật giả.

**Mặc định chung:** Telex; cách đặt dấu hòa/thúy; gõ tắt bật; gợi ý bật; đọc sau Space tắt. Các mở rộng dưới đây tắt nếu chưa được chọn rõ ràng. Tất cả vẫn dùng cùng engine, range ownership, NFC, macro và prepare/resolve của **engine_contract.md**.

## 1. Simple Telex: định nghĩa riêng của sản phẩm

“Simple Telex” được các sản phẩm dùng với những khác biệt; tài liệu này không tuyên bố một chuẩn chung. Trong Bộ gõ tiếng Việt, chọn quy tắc sau để có một mode dễ giải thích:

- Giữ aa/ee/oo, aw/ow/uw, dd và s/f/r/x/j/z.
- Cho phép thanh ở cuối token như Telex chính.
- Dấu mũ/móc/trăng và dd chỉ tạo khi chữ đích vừa được gõ và ở cuối token đang sở hữu; không tìm ngược qua phụ âm cuối để đổi một chữ cũ.
- Không tự dùng shortcut uow → ươ; người dùng gõ **uwow → ươ**.
- Không có w đứng riêng → ư, không có [ ], không Quick Telex. Các mục tương ứng disabled khi mode này chọn, có giải thích.
- Escape phím điều khiển lặp vẫn như Telex: **doww → dow**, **mixx → mix**.
- Giữ mọi quy tắc an toàn, đặt thanh và kiểm tra prefix/commit của engine chính.

Ví dụ nghiệm thu: aa → â; ow → ơ; uwow → ươ; tieengs → tiếng; w → w; dowwnload → download. Nếu người dùng muốn Simple Telex theo một phần mềm cụ thể sau này, thêm rule_version mới và corpus đối chiếu, không âm thầm đổi hành vi đã phát hành.

## 2. Quick Telex

### 2.1 Phạm vi

Chỉ có hiệu lực khi method=Telex và quick_telex=true. Mặc định false. Chỉ nhận cặp đầu token, trước khi có nguyên âm hoặc một chữ literal khác; không thay tất cả cặp trong toàn văn bản.

OpenKey công khai nhóm ánh xạ Quick Telex này [A2]. Sản phẩm sử dụng ánh xạ đã biết, còn phạm vi, escape và thứ tự ưu tiên dưới đây là quy ước riêng.

| Hai phím đầu | Phụ âm hiển thị | Ví dụ nguyên chuỗi |
|---|---|---|
| cc | ch | ccaof → chào |
| gg | gi | ggas → giá |
| kk | kh | kkong → khong |
| nn | ng | nnayf → ngày |
| qq | qu | qqas → quá |
| pp | ph | ppoos → phố |
| tt | th | ttichs → thích |

kk đã sinh kh và pp đã sinh ph; người dùng không gõ thêm h nữa. UI lấy ví dụ trực tiếp từ fixture để công thức không bị lặp phụ âm.

### 2.2 Escape và case

- cc → ch; thêm c ngay sau đó → cc và vào literal cho hết token.
- gg → gi; thêm g → gg; nn → ng; thêm n → nn.
- cC hoặc Cc → Ch; CC → CH. Với cặp thường cc → ch. Khi chỉ một phím viết hoa, chữ đầu của expansion viết hoa; hai phím viết hoa thì expansion toàn hoa.
- Với bảo vệ acronym bật, token đủ điều kiện bảo vệ ưu tiên giữ raw, không Quick Telex.
- Raw alias vẫn lưu cc/gg..., vì vậy macro rõ ràng có thể trúng raw tại Space.
- Tắt Quick Telex: cc, gg, nn giữ nguyên; không được xử lý phần chuỗi có sẵn khi người dùng vừa bật công tắc giữa token.

Không thêm các mẹo f→ph, j→gi, w→qu hoặc phụ âm cuối g/h/k nếu chưa có hợp đồng riêng; chúng xung đột với dấu và yêu cầu học gõ. Tên Quick Telex không phải lý do để tự mở rộng chức năng.

## 3. w đứng riêng và phím [ ]

Hai tùy chọn độc lập, chỉ cho Telex đầy đủ:

| Tùy chọn | Tắt | Bật |
|---|---|---|
| w đứng riêng → ư | w là w | w ở đầu token trống → ư; W → Ư |
| Phím [ ] | ký hiệu bình thường | [ → ư; ] → ơ |

w sau a/o/u vẫn là phím tạo ă/ơ/ư dù tùy chọn w đứng riêng đang tắt. Tùy chọn chỉ điều khiển w không có nguyên âm đích. w sau một phụ âm đầu chưa có nguyên âm không được đoán thành ư nếu chưa có rule rõ ràng.

Khi w đứng riêng bật: ww → w theo escape; ws → ứ. Khi phím [ ] bật: [s → ứ, ]f → ờ. Nếu người dùng cần gõ dấu ngoặc trong code, ưu tiên profile tắt shortcut hoặc mode Anh.

Teacher bar phải hiển thị công thức đúng các tùy chọn đang có; không quảng bá w → ư khi tính năng tắt.

## 4. VIQR là kiểu gõ, không phải bảng mã đầu ra

VIQR ở trang Kiểu gõ nhập ký tự theo các ký hiệu ASCII rồi xuất **Unicode NFC**. Bộ chuyển mã VIQR trong Công cụ là tính năng khác. Không đổi encoding của DB, file JSON hoặc toàn app chỉ vì người dùng chọn VIQR.

Ánh xạ ký hiệu tham chiếu RFC 1456 [A1]. Dùng phím ASCII chính xác, không tự đồng nhất dấu nháy cong U+2019 với apostrophe U+0027.

| Tác dụng | Phím |
|---|---|
| â/ê/ô | ^ sau nguyên âm phù hợp |
| ă | ( |
| ơ/ư | + |
| đ | dd |
| Sắc | apostrophe ' — U+0027 |
| Huyền | grave accent — U+0060 |
| Hỏi | ? |
| Ngã | ~ |
| Nặng | . |
| Xóa thanh | 0 |
| Nhập ký tự nguyên dạng | backslash \ trước ký tự |

Phím dấu chữ chỉ biến đổi một đích hợp lệ. Thanh có thể đặt sớm hoặc cuối token, vẫn dùng bộ phân tích âm tiết chung. Ví dụ **a^' → ấ**, **tie^ng' → tiếng**, **tie^'ng → tiếng**.

### 4.1 Dấu câu và backslash

UniKey hướng dẫn dùng backslash trước ký hiệu cần giữ nguyên, ví dụ dấu hỏi hoặc dấu chấm [A3]. Quy tắc chính xác cho sản phẩm:

1. Backslash mở trạng thái EscapeNext. Khi đang chờ, giữ backslash hiển thị ở cuối composition để không làm mất ký tự nếu focus rời đi.
2. Ký tự thường kế tiếp thay backslash tạm bằng chính ký tự đó và bỏ mọi diễn giải VIQR cho ký tự này.
3. Nếu ký tự được escape là dấu câu, nó là dấu câu thực và kết thúc token theo quy tắc boundary.
4. Hai backslash liên tiếp cho ra một backslash nguyên dạng.
5. Nếu gặp Space/Enter/Tab ngay khi EscapeNext đang chờ, giữ backslash như chữ literal và chèn boundary; không nuốt ranh giới.
6. Backspace trong trạng thái chờ xóa backslash hiển thị và hủy EscapeNext.
7. Focus đổi: nếu range cũ còn áp dụng được, commit backslash đã hiển thị; dù thế nào cũng không đem trạng thái EscapeNext sang app mới.

Ví dụ:

| Chuỗi phím VIQR | Kết quả |
|---|---|
| tan? | tản |
| tan\? | tan? |
| a. | ạ |
| a\. | a. |
| a\+ | a+ |
| \\ | \ |
| d\d | dd |
| a'0 | a |

VIQR dùng escape một ký tự; **không áp dụng nguyên xi escape trả cả raw token của Telex/VNI**. Vì vậy mode VIQR phải có state machine riêng cho dấu câu.

Quy ước lặp riêng của sản phẩm:

- Nếu một ký hiệu thanh VIQR đang được lặp ngay sau khi đã tạo đúng thanh đó, ký hiệu lặp được chèn như dấu câu literal, giữ thanh đã có: a.. → ạ.; a?? → ả?.
- Lặp ^ sau khi chữ đã có mũ: a^^ → â^; ký hiệu thứ hai là literal.
- dd tạo đ, nhưng ddd → đd. Muốn dd nguyên dạng dùng d\d hoặc chuyển mode Anh.
- Đây là quyết định để kết thúc câu rõ ràng; không gọi nó là hành vi chuẩn của mọi bộ gõ VIQR.

Gợi ý VIQR với o: **ơ = o + +**, **ô = o + ^**. Để tránh khó đọc công thức có hai dấu cộng, UI có thể dùng keycap cho phím “+” và tooltip “Gõ phím cộng để thêm móc”. Công thức và remaining_keys phải do engine cung cấp.

## 5. Bảo toàn hoa/thường và bảo vệ từ viết HOA

Hai khái niệm phải tách thành hai field, tránh một checkbox mơ hồ:

### 5.1 preserve_uppercase — bảo toàn case chữ gốc

Đây là hành vi chuẩn bật mặc định của engine: A + s → Á; D + d → Đ; TIEENGS → TIẾNG. Tắt một tiện ích nâng cao không được làm engine tự lowercase mọi chữ.

### 5.2 protect_uppercase_tokens — bảo vệ acronym, tùy chọn nâng cao

Mặc định **false**. Nhãn UI: **“Giữ từ viết HOA nguyên dạng (API, HTTP)”**.

Khi bật, nếu raw token có ít nhất hai chữ ASCII A–Z và mọi chữ alphabetic đều viết hoa, giữ raw token thay vì diễn giải dấu. Có thể có chữ số trong token; một chữ hoa đơn lẻ chưa đủ điều kiện.

- AS → AS; TIEENGS → TIEENGS khi bật.
- As → Á vì có chữ s thường.
- A1 trong VNI → Á vì chỉ có một chữ alphabetic.
- API1 trong VNI giữ API1 khi bảo vệ bật.
- Nếu token sau đó xuất hiện chữ thường, bỏ protected state và rebuild toàn raw theo mode hiện tại trong range đang sở hữu.
- Macro đã khai báo rõ ràng vẫn được phép mở rộng tại boundary; preserve_value/smart_case là chính sách riêng.

Đây là lựa chọn sản phẩm, không suy đoán một chuỗi HOA luôn là từ tiếng Anh. Giải thích tác động ngay dưới checkbox để người dùng biết muốn gõ TIẾNG thì phải tắt bảo vệ acronym.

## 6. Tự viết hoa đầu câu

Mặc định false. Chỉ viết hoa chữ alphabetic đầu tiên khi engine biết context đang ở đầu câu:

- Ô Gõ thử trống do app sở hữu có known_sentence_start=true.
- Sau dấu kết câu literal . ! ? và Space, hoặc Enter do chính session quan sát.
- Khi focus vào một app khác và không đọc/xác minh được vị trí trong tài liệu, trạng thái đầu câu là UNKNOWN: không tự viết hoa từ đầu tiên vì đoán.

Không đổi kiểu hoa của những chữ còn lại. Macro được resolve trước, sau đó viết hoa chữ đầu nếu bật: ko + Space ở đầu câu → Không. Không title-case cả cụm “thành phố hồ chí minh”.

Dấu nặng VIQR chưa phải dấu chấm kết câu. Chỉ dấu chấm literal sau escape hoặc quy tắc lặp mới là sentence boundary. Tắt chức năng không được sửa hồi tố những câu đã gõ.

Các chữ viết tắt và số thập phân cần corpus riêng. Không tuyên bố bộ tự viết hoa hiểu đầy đủ mọi câu tiếng Việt; vì vậy mặc định tắt và có thể override theo app.

## 7. Cho phép k làm phụ âm cuối

Mặc định false. UI ghi **“Cho phép âm cuối k — ví dụ Đắk Lắk”**.

Khi bật, validator cho k là coda trong nhóm cấu trúc đã cho phép; phím k vẫn là chữ k, không biến thành c. Không gộp với shortcut phụ âm cuối k→ch của sản phẩm khác.

Ví dụ nghiệm thu:

- Telex Ddawsk + Space + Lawsk → Đắk Lắk khi cho phép k bật.
- Telex ddawsk + Space → đắk khi bật.
- Khi tắt và validator phân loại ứng viên chứa final k là INVALID, restore_invalid_on_commit=true phục hồi raw; nếu người dùng đã tắt kiểm tra chính tả thì giữ chữ đã diễn giải.

Chỉ thay quy tắc validator đối với final k; không coi mọi tổ hợp k là từ Việt đúng hay lấy bảng tên địa danh thay cho phân tích âm tiết.

## 8. Các tùy chọn nâng cao còn lại

| Tính năng | Quy tắc cần giữ |
|---|---|
| Kiểm tra chính tả | Validator âm tiết: VALID, PREFIX, INVALID, UNKNOWN; không sửa nghĩa/câu bằng AI |
| Khôi phục phím với từ sai | Xét ở commit; UNKNOWN giữ nguyên, INVALID mới phục hồi khi bật |
| Gõ tự do | Cho phép các thứ tự dấu hợp lệ; không hứa dấu trước khi có nguyên âm |
| Sửa từ vừa gõ | Chỉ owned verified range; không tự ăn s sau Space |
| Macro có số | Bật riêng; lookup raw trước giải quyết ứng viên; không vô hiệu số VNI |
| Dấu hòa/hoà | Hai lựa chọn độc lập kiểu gõ, mặc định hòa/thúy |
| Replace / Preedit | Là chiến lược adapter/commit, không phải hai engine khác nhau |
| Unicode NFC / NFD | NFC là mặc định; NFD là output mode nâng cao có bộ test riêng; DB vẫn lưu NFC |
| TCVN3 / VNI Windows | Bộ chuyển mã có map kiểm thử, không phải VNI input mode |

Không đưa “Chrome chờ ACK” vào UI nếu thực tế chỉ có timer. Nếu chưa đọc/xác minh được kết quả, trạng thái phải là SubmittedUnverified như hợp đồng adapter.

## 9. Thứ tự triển khai và tiêu chí mở chức năng

1. Telex/VNI đầy đủ và bộ golden core/pipeline trước.
2. Bật w riêng, [ ], k cuối và bảo vệ acronym qua test theo cấu hình.
3. Quick Telex, kiểm tra vị trí đầu token và triple-key escape.
4. Simple Telex với khác biệt được khóa bằng test.
5. VIQR với state machine dấu câu/backslash và sửa text an toàn.
6. Chuyển mã ngoài Unicode chỉ mở khi map, import/export và kiểm thử round-trip có kết quả.

Mỗi nhóm có golden fixture riêng; không chạy lại toàn bộ test Telex dưới method VIQR vì quy tắc escape khác nhau. Khi một nhóm chưa triển khai, API phải trả UnsupportedFeature và UI disabled có lý do. Không trả Success với output unchanged để giả bộ hỗ trợ.

## Nguồn

- **[A1] RFC Editor, RFC 1456 — mục VIQR mnemonics:** https://www.rfc-editor.org/info/rfc1456/ . Dùng để đối chiếu ký hiệu, không đồng nhất bản mô tả encoding lịch sử với toàn bộ logic một IME hiện đại.
- **[A2] OpenKey, README chính thức — Quick Telex:** https://github.com/tuyenvm/OpenKey . Chỉ tham khảo ánh xạ công khai; không sao chép implementation.
- **[A3] UniKey, hướng dẫn chính thức — kiểu gõ VIQR và phím thoát:** https://www.unikey.org/support/ukmanual.html .

Các lựa chọn về Simple Telex, cách lặp VIQR, phạm vi Quick Telex, acronyms và lifecycle trong tài liệu là **quy ước được đề xuất rõ ràng cho Bộ gõ tiếng Việt**, cần giữ version khi phát hành.
