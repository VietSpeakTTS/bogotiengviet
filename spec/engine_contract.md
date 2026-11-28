# Hợp đồng lõi gõ — Bộ gõ tiếng Việt V1.0

**Trạng thái:** đặc tả hành vi để triển khai; chưa phải bằng chứng một engine đã chạy hoặc đã vượt qua bộ kiểm thử. Các ca trong **tests/golden_cases.json** là đầu vào và kết quả kỳ vọng; Claude Code phải viết runner và engine thực, rồi báo cáo pass/fail thật.

**Phạm vi bắt buộc V1:** Telex, VNI, Unicode NFC, gõ dấu sớm/muộn, escape về chữ thô, xóa ký tự hiển thị, gõ tắt, sự kiện cho thanh học gõ và phát âm sau Space. Simple Telex, VIQR và Quick Telex là nhóm mở rộng riêng: chỉ đưa vào giao diện sử dụng sau khi có hợp đồng, dữ liệu và kiểm thử tương ứng; không tạo công tắc bật mà không có tác dụng.

## 1. Những quyết định không được tự đổi khi code

1. Lõi được viết bằng C++20, không gọi Win32, COM, SQLite, mạng, clipboard, bộ phát âm hay giao diện. Adapter Windows chuyển sự kiện sang lõi và thực hiện các đề nghị thay đổi văn bản.
2. Giữ phím thô của token đang gõ, nhưng **raw keys không phải mô hình duy nhất cho mọi thao tác sửa**. Gõ nối tiếp có thể dựng lại từ đầu. Backspace/selection/caret change phải dùng trạng thái chữ hiển thị và quyền sở hữu range.
3. Một sự kiện phím chỉ có **một chủ xử lý**: TSF hoặc adapter tương thích, không đồng thời cả hai.
4. Mọi chuỗi do engine xuất ra là NFC. Không chuẩn hóa lại toàn bộ tài liệu của ứng dụng đích. Chuỗi có sẵn chỉ được thay đổi trong range đang sở hữu hợp lệ.
5. Khi token hợp lệ với tiếng Việt, ưu tiên diễn giải tiếng Việt: **mix → mĩ**, **too → tô**. Không dùng nhận diện tiếng Anh để ghi đè hai kết quả này.
6. Escape là hành vi đã chốt cho sản phẩm này: **dow + w → dow**, **mix + x → mix**, **too + o → too**. Phím lặp cuối đóng vai trò lệnh hủy; token vào chế độ literal cho đến ranh giới.
7. Mặc định đặt dấu theo mẫu **hòa, thúy**. Tùy chọn còn lại theo mẫu **hoà, thuý**. Dùng ví dụ trong UI để người dùng phân biệt; không chỉ dựa vào tên “cũ/mới”.
8. Telex **z** và VNI **0** chỉ xóa **dấu thanh**, giữ mũ, móc, trăng và đ: **tiếng + z → tiêng**, **tô + z → tô** khi z được nhận là lệnh xóa thanh. Quy tắc này là quyết định sản phẩm.
9. Gõ tắt xét raw alias ở ranh giới, trước khi lựa chọn phục hồi từ không hợp lệ; alias khai báo rõ ràng được ưu tiên hơn việc phím của nó có thể diễn giải thành dấu.
10. Không đọc lại từ trước chỉ vì phím đầu của từ mới là s/f/r/x/j. **tiêng + s → tiếng** trong token hiện tại; **tiêng + Space + s** bắt đầu token mới.

## 2. Mô hình dữ liệu

### 2.1 Cấu hình bất biến trong một phiên gõ

Mỗi token chụp một cấu hình đã resolve từ mặc định và hồ sơ ứng dụng:

| Trường | Mặc định | Ý nghĩa |
|---|---|---|
| method | telex | telex hoặc vni trong V1 |
| vietnamese_enabled | true | false: văn bản đi qua; macro khi tắt Việt là lựa chọn riêng |
| tone_placement | traditional | traditional: hòa/thúy; modern: hoà/thuý |
| free_mark_order | true | Đặt dấu sau khi đã có nguyên âm, ở giữa hoặc cuối token |
| spelling_check | true | Kiểm tra cấu trúc âm tiết, không phải AI sửa nghĩa |
| restore_invalid_on_commit | true | Chỉ phục hồi raw tại commit nếu validator xác định INVALID |
| standalone_w_to_u | false | Bật riêng nếu muốn w đứng đầu token → ư |
| bracket_shortcuts | false | Bật riêng [ → ư, ] → ơ |
| macro_enabled | true | Tra alias ở ranh giới được bật |
| macro_when_vietnamese_off | false | Mặc định tắt để chế độ Anh thật sự trực tiếp |
| macro_with_digits | false | Chỉ alias có số chịu điều khiển này |
| macro_case_policy | preserve_value | Giữ nguyên giá trị đã lưu, ví dụ vn → Việt Nam |
| macro_trigger_space | true | Space là trigger mặc định |
| macro_trigger_enter/tab | false | Bật riêng |
| macro_trigger_punctuation | false | Chỉ mở rộng ở dấu câu nếu người dùng bật |
| undo_macro | false | Backspace ngay sau macro phục hồi alias; bật riêng có giải thích |
| auto_capitalize_sentence | false | Viết hoa sau đầu câu khi được bật |
| preserve_uppercase | true | Phím dấu không làm mất kiểu hoa của chữ gốc |
| teacher_enabled | true | Bật/tắt thanh công thức; không thay đổi phép gõ |
| speech_enabled | false | Chỉ tạo sự kiện phát âm khi được bật |
| reopen_previous_owned_token | false | Mặc định tắt; hồ sơ ứng dụng bật có điều kiện |

Đổi kiểu gõ, bật/tắt Việt hoặc thay đổi hồ sơ khi có composition phải hoàn tất chữ đang hiển thị theo cấu hình cũ, sau đó mở token mới theo cấu hình mới. Không diễn giải lại những phím trước đó bằng kiểu gõ mới; không coi đổi kiểu là Space để phát âm.

### 2.2 TokenState

TokenState tối thiểu chứa:

- session_id, focus_generation, document_generation, token_id.
- input_method và cấu hình snapshot.
- phase: Empty, Composing, LiteralEscaped, LiteralOverflow, Suspended.
- raw_events: phím chữ của đợt append hiện tại, giữ nguyên hoa/thường.
- semantic_seed: chữ đã xác lập trước đợt append, cần cho Backspace hoặc mở lại range.
- rendered_nfc: chuỗi hiển thị hiện tại.
- tone_intent và shape_intents tách biệt.
- normalized onset/nucleus/coda và trạng thái validator: VALID, VALID_PREFIX, INVALID, UNKNOWN.
- last_transform: loại dấu, phím đã dùng, raw offset, biến đổi có thật hay không.
- owned_range_token: định danh do adapter cấp, không phải tọa độ màn hình.
- pending_edit_id và undo checkpoint giới hạn trong token.
- last_commit: chỉ giữ token vừa sở hữu nếu cấu hình cho phép sửa lại; không giữ lịch sử gõ toàn ứng dụng.

**Giới hạn đề xuất:** tối đa 256 raw events và 64 grapheme trong một token đang phân tích. Khi vượt giới hạn, commit phần đã có và chuyển phần tiếp theo sang literal đến ranh giới; tuyệt đối không cắt bỏ văn bản người dùng. Đây là giới hạn bộ nhớ/độ trễ được lựa chọn, không phải giới hạn độ dài từ tiếng Việt.

### 2.3 Sự kiện vào và đề nghị ra

Các sự kiện logic được dùng thống nhất trong adapter và test runner:

- TextKey: một Unicode scalar sau xử lý layout, không phải paste/IME composition bên ngoài.
- Backspace.
- Boundary: Space, Enter, Tab, dấu câu.
- ModeChange.
- FocusChanged hoặc ContextInvalidated.
- ExternalSelectionChanged / ExternalEdit.
- ReopenOwnedRange: yêu cầu rõ ràng, có snapshot và range đã xác minh.
- ApplyAccepted / ApplyRejected.

Engine trả **EditProposal**, không trực tiếp phát Backspace/SendInput:

~~~cpp
struct EditProposal {
    uint64_t edit_id;
    uint64_t focus_generation;
    uint64_t document_generation;
    OwnedRangeToken range;
    std::u16string expected_before;
    std::u16string replacement;
    bool consume_key;
    bool commits_token;
    std::vector<DeferredEffect> after_apply;
};
~~~

Đây là mô hình hợp đồng, không buộc tên struct giống hệt trong implementation. expected_before phải được đối chiếu hoặc thay bằng revision/range identity đủ mạnh của ứng dụng. Số đơn vị UTF-16 không đồng nghĩa số ký tự hiển thị hay số lần bấm Backspace. DeferredEffect chứa MacroExpanded, TeacherChanged hoặc SpeechRequested; chỉ chạy hiệu ứng làm thay đổi bên ngoài sau ApplyAccepted.

Nếu range không còn hợp lệ: hủy proposal, tăng generation, bỏ trạng thái phân tích, cho sự kiện mới đi theo chính sách pass-through rõ ràng. Không phát chuỗi xóa mù để “cố sửa”. ApplyRejected không tự retry bằng clipboard vì adapter có thể đã áp dụng một phần.

### 2.4 Ràng buộc với contracts/input_engine.hpp

Header bàn giao dùng tên **EditPlan**, **prepare()**, **resolve()** và chuỗi UTF-32 để làm rõ đơn vị scalar. Mẫu UTF-16 ở mục 2.3 chỉ minh họa đề nghị sửa range của Windows; khi viết code lấy header làm bề mặt API, chuyển UTF-32 ↔ UTF-16 tại adapter, không dùng số scalar như số code unit của TSF.

Quy ước receipt:

- **Applied:** edit đã được thực hiện trong context/range hợp lệ, qua TSF edit session hoặc readback tương đương. Cho phép cập nhật trạng thái xác nhận và xuất confirmed_commit đúng một lần.
- **StateOnly:** chỉ cập nhật trạng thái nội bộ như reset, bypass hoặc đổi option; không khẳng định phím pass-through đã được ứng dụng ghi vào tài liệu.
- **SubmittedUnverified:** SendInput/forwarding đã gửi nhưng chưa có bằng chứng ứng dụng áp dụng. Có thể giữ shadow token phục vụ một adapter tương thích đã chọn; synchronization phải là UnverifiedShadow. Không mở lại từ cũ, không tự nhận có range xác minh, không phát confirmed_commit/TTS.
- **RejectedStaleContext/Failed:** vô hiệu ownership, không rollback mù văn bản của app. Không làm mất pending plan mới hơn chỉ vì một receipt cũ về trễ.

prepare() chỉ tạo trạng thái ứng viên; một session chỉ có một plan chưa resolve. Queue và xử lý timeout thuộc adapter, không được chặn lâu đường phím. reset() vô hiệu pending và tăng epoch; plan_id/event_id không được tái dùng khiến receipt cũ khớp với một plan mới.

Với Space ở đường TSF, ưu tiên consume phím và chèn boundary cùng transaction commit. Nếu để Space pass-through, không được đồng thời tự chèn nó. Chỉ phát giọng nói khi receipt xác nhận sự kiện commit tương ứng theo contract; gửi phím thành công không tự biến thành Applied.

Suggestion click phải kèm plan_id và context generation từ EditPlan, dù struct Suggestion chỉ chứa nội dung hiển thị. Không nhận thao tác trên một chip cũ sau khi focus hoặc token thay đổi.

## 3. Bảng phím bắt buộc

Các ánh xạ nền tảng Telex/VNI có trong tài liệu chính thức UniKey [S1]. Bảng này áp dụng chúng vào đặc tả của sản phẩm; các chính sách escape, gõ tắt, thứ tự và mặc định ở phần khác là quyết định riêng.

| Kết quả / dấu | Telex | VNI |
|---|---|---|
| â, ê, ô | aa, ee, oo | a6, e6, o6 |
| ă, ơ, ư | aw, ow, uw | a8, o7, u7 |
| đ | dd | d9 |
| Sắc, huyền, hỏi, ngã, nặng | s, f, r, x, j | 1, 2, 3, 4, 5 |
| Xóa thanh | z | 0 |

Phím dấu viết thường hoặc viết hoa đều có thể điều khiển chữ gốc; kiểu hoa của chữ gốc được giữ. Ví dụ A + s → Á; D + d → Đ; Tieengs → Tiếng.

### 3.1 Không xử lý bằng chuỗi replace tùy tiện

Không được xây engine bằng các lệnh thay “aa”, “ee”, “os” trên cả văn bản. Một token phải được phân tích thành phụ âm đầu, cụm nguyên âm, phụ âm cuối; ý định thanh và dấu chữ được gắn đúng vị trí. Mỗi lần thêm chữ có thể làm vị trí thanh thay đổi, vì vậy rebuild từ sự kiện của token và semantic_seed.

Ví dụ **hofang**, **hoafng**, **hoangf** phải cùng ra **hoàng**. Trong hai kiểu đặt dấu, hoàng vẫn giữ cùng vị trí thanh; lựa chọn hòa/hoà chỉ khác ở các tổ hợp mở phù hợp. **tieesng** và **tieengs** cùng ra **tiếng**.

Không hứa nhận phím thanh đứng trước nguyên âm. Khi chưa có đối tượng hợp lệ, phím là chữ/số thông thường: **sa → sa**, **1a → 1a**. “Gõ dấu trước” ở yêu cầu được hiểu là trước các chữ còn lại của từ sau khi nguyên âm đã xuất hiện.

### 3.2 Dữ liệu âm tiết và đặt dấu

Triển khai một bảng dữ liệu có phiên bản cho onset, nucleus, coda, điều kiện kết hợp và tone target. Không dùng heuristic “chọn nguyên âm cuối” làm quy tắc tổng quát.

Các nhóm bắt buộc có trong corpus:

- Nguyên âm đơn và nguyên âm có mũ/móc/trăng.
- Các vần mở oa, oe, uy với hai chính sách thanh.
- Các vần có phụ âm cuối, bao gồm iê, uô, ươ, uyê.
- Vai trò của u trong qu và i trong gi: **quas → quá**, **gias → giá**, nhưng **gif → gì**, không loại toàn bộ i theo một if chung.
- Dấu thanh được thay thế bởi thanh mới: **asf → à**, **a12 → à**.
- Thanh và hình dạng chữ độc lập: **asw → ắ**, **awf → ằ**; thứ tự gõ sớm/muộn được kiểm thử.
- Tổ hợp ươ thông dụng: **uwow → ươ**, **uow → ươ** trong Telex chuẩn của sản phẩm; **u7o7 → ươ** trong VNI. VNI không tự xem uo7 là cả ươ nếu chưa có quy tắc riêng được chốt.

Danh sách từ tiếng Việt trong SQLite không quyết định nơi đặt dấu. Một tên riêng hoặc từ ít gặp không được mất dấu chỉ vì chưa có trong từ điển. Validator âm tiết phải tách khỏi từ điển gõ tắt.

VALID_PREFIX vẫn cho hiển thị dấu lúc đang gõ. Chỉ tại commit mới xét phục hồi INVALID. UNKNOWN không được tự đổi về raw; cần ưu tiên giữ văn bản đã hiển thị. Tắt kiểm tra chính tả hoặc bật gõ tự do phải cho phép trường hợp ngoài âm tiết thông thường mà không tự xóa dấu.

## 4. Escape: thêm lại phím điều khiển để gõ tiếng Anh

### 4.1 Điều kiện kích hoạt

Escape chỉ kích hoạt nếu:

1. Sự kiện trước ngay trong token là một phím tạo biến đổi chữ/dấu thành công.
2. Phím hiện tại trùng phím điều khiển đó, so sánh không phân biệt hoa/thường.
3. Cùng focus/range/generation; không có cursor move, paste, selection hay thao tác khác chen vào.

Khi đó:

- Lấy raw keys trước phím lặp cuối, bỏ cách diễn giải tiếng Việt của đợt raw này.
- Xuất raw đó dưới dạng literal; không thêm phím lặp cuối vào văn bản.
- Giữ literal cho phần còn lại của token.
- Thanh học gõ ẩn gợi ý dấu cho token đang escaped.
- Sau Space hoặc ranh giới, token mới trở lại chế độ Việt.

### 4.2 Ví dụ bắt buộc

| Sự kiện | Các trạng thái quan trọng | Cuối cùng |
|---|---|---|
| doww | d → do → dơ → dow | dow |
| dowwnload | đến doww đã escaped; nload đi thẳng | download |
| mixx | mi → mĩ → mix | mix |
| tooo | to → tô → too | too |
| ass | a → á → as | as |
| ddd | d → đ → dd | dd |
| a66 (VNI) | a → â → a6 | a6 |
| a11 (VNI) | a → á → a1 | a1 |

Hành vi khôi phục **cả raw token** là lựa chọn của Bộ gõ tiếng Việt, không khẳng định giống mọi Telex hiện có. Nếu raw có nhiều biến đổi trước đó thì toàn bộ raw của đợt append được trả lại; không chỉ gỡ thanh cuối. Nếu đã Backspace/rebase, semantic_seed trước đợt raw được giữ nguyên và chỉ đợt raw còn biết mới có thể restore.

**Ví dụ ranh giới:** doww + Space + too → dow tô. Không khóa chế độ Anh cho những từ tiếp theo.

## 5. Backspace, caret, selection, paste

### 5.1 Backspace trong range đang sở hữu

Backspace xóa **grapheme đang hiển thị cuối cùng**, sau đó xây semantic_seed mới và xóa raw history cũ. Dấu của các chữ còn lại được giữ.

- tieengs → tiếng → Backspace → tiến.
- tieengs → tiếng → Backspace × 2 → tiế.
- aas → ấ → Backspace → rỗng.
- dduwowngf → đường → Backspace → đườn.

Không pop phím s ra khỏi raw để biến tiếng thành tiêng. Không xóa một UTF-16 code unit của emoji/surrogate hoặc một dấu kết hợp riêng nếu đang chịu trách nhiệm sửa range Unicode. Khái niệm grapheme và dạng NFC tham chiếu [S2], [S3].

Sau khi rebase, tiếp tục gõ vẫn được: tiếng → Backspace → tiến → g → tiếng. Phải giữ tone intent còn lại khi thêm chữ lại.

### 5.2 Trường hợp không sở hữu range

Nếu caret chuyển đi, người dùng click chọn chữ, app sửa nội dung tự động, Undo của app xảy ra, nhận paste hoặc app khác chiếm focus: đóng/huỷ trạng thái theo khả năng adapter và quên raw token. Không sửa nội dung cũ bằng vị trí đoán.

Paste được coi là văn bản đã có, không phát lại từng chữ như phím Telex. Ví dụ paste “download” giữ nguyên “download”; không biến thành một token mô phỏng gõ. Paste không kích hoạt macro hoặc TTS mặc định.

Khi selection không rỗng, việc thay selection của app là một thao tác riêng. Engine chỉ bắt đầu token mới sau khi adapter nhận được range mới hợp lệ. Test integration phải xác minh text trước/sau selection không bị sửa.

### 5.3 Mở lại từ vừa gõ

Tính năng này chỉ hoạt động nếu app/profile cho phép và adapter xác minh được nguyên vẹn range vừa commit. Tình huống ưu tiên:

1. Gõ tiêng rồi Space.
2. Backspace xóa Space.
3. Adapter biết caret đang ở cuối đúng range tiêng của phiên trước.
4. ReopenOwnedRange(tiêng) tạo semantic_seed.
5. Gõ s → tiếng.

Nếu thiếu bằng chứng ở bước 3, Backspace do ứng dụng tự xử lý và không mở lại range. Không quét cả tài liệu để tìm một từ giống vậy.

## 6. Gõ tắt và SQLite

### 6.1 Pipeline tại ranh giới

1. Chụp raw_alias và rendered candidate.
2. Tìm alias trong snapshot bộ nhớ đã lấy từ SQLite: scope app cụ thể trước, rồi global.
3. Chỉ xét alias có số nếu macro_with_digits=true.
4. Nếu trúng alias và trigger được bật: lấy replacement, chuẩn hóa NFC, áp dụng case policy đã chọn.
5. Nếu không trúng: hoàn tất diễn giải tiếng Việt và quyết định restore INVALID theo cấu hình.
6. Đề nghị thay range một lần; thêm ký tự ranh giới đúng một lần.
7. Sau ApplyAccepted mới phát MacroExpanded/SpeechRequested và cập nhật thống kê.

Không query SQLite đồng bộ ở mỗi keystroke. DB worker xuất immutable snapshot có generation; engine chỉ tra hash map/trie đang được sở hữu an toàn. Alias thay đổi giữa token có hiệu lực từ token mới, tránh cùng một chuỗi ra hai kết quả do timing.

Mặc định **Space** mở rộng, Enter/Tab tùy chọn tắt. Dấu câu không mở rộng mặc định; chỉ mở rộng nếu macro_trigger_punctuation hoặc trigger riêng của mục từ được bật rõ. Dấu câu kết thúc token, do đó ko + dấu phẩy + Space vẫn là “ko, ” nếu chỉ bật Space; không mở rộng hồi tố phía trước dấu phẩy.

### 6.2 Hoa/thường

- Lookup mặc định không phân biệt hoa/thường với NFC + canonical casefold key được tạo ở tầng dữ liệu.
- preserve_value: vn, VN, Vn cùng trả **Việt Nam**, chính xác như dữ liệu.
- smart_case là tùy chọn: alias toàn hoa → replacement toàn hoa; alias viết hoa đầu → viết hoa ký tự đầu replacement; alias thường → giữ replacement. Không tự Title Case từng từ.
- Có thể cho từng macro override case policy.
- Auto-capitalize đầu câu áp dụng sau macro nếu bật; nó không được âm thầm bật mặc định.

Các xung đột lookup phải phát hiện khi nhập/import; không dựa vào SQLite NOCASE như thể nó casefold mọi Unicode. DB schema/implementation do tài liệu chính quy định.

### 6.3 Undo macro

Mặc định undo_macro=false: Backspace vẫn xóa ký tự hiển thị, hoặc người dùng dùng lệnh Hoàn tác gõ tắt/native Undo khi adapter hỗ trợ. Nếu cấu hình undo macro bật, Backspace ngay sau một expansion thành công có thể phục hồi raw alias và bỏ boundary vừa chèn, **chỉ khi toàn bộ range expansion + boundary vẫn được xác minh**. Ví dụ “thành phố hồ chí minh ” → Backspace → “tphcm”.

Sau undo, suppress_expansion_once=true cho cùng token; Space ngay sau đó tạo “tphcm ”, không lập tức bung lại. Nếu người dùng sửa token thì bỏ cờ này. Khi mất range ownership, giao Backspace cho app; không xóa cụm theo độ dài đã ghi nhớ.

### 6.4 Macro có số trong VNI

Ví dụ alias a1=địa chỉ A1 có thể đã hiển thị á lúc đang gõ. Nếu macro_with_digits=true, tại Space raw alias a1 vẫn trúng và trả “địa chỉ A1 ”. Nếu false, kết quả là “á ”.

Không vô hiệu hóa toàn bộ phím số VNI chỉ vì người dùng bật macro có số. Tránh mở rộng prefix: alias ko không khớp koto, alias tphcm không khớp xtphcm.

## 7. Thanh học gõ

Thanh là một kết quả truy vấn của engine cho token/context hiện tại, không tự đọc toàn bộ nội dung đang nhập ở app khác. Suggestion chứa:

~~~cpp
struct Suggestion {
    std::u16string result_glyph;
    std::u16string full_formula;
    std::u16string remaining_keys;
    std::u16string explanation;
    uint64_t token_id;
    uint64_t generation;
};
~~~

Khi token là o:

- Telex: **ơ = o + w**, **ô = o + o**.
- VNI: **ơ = o + 7**, **ô = o + 6**.

Tooltip lần lượt chỉ dẫn “Gõ thêm w để được ơ”, “Gõ thêm o để được ô”; VNI đổi sang 7/6. Công thức đầy đủ phải thấy ngay trong chip, không chỉ xuất hiện khi hover.

Các nhóm tiếp theo: a → â/ă; e → ê; u → ư; d → đ; khi đã có nguyên âm có thể gợi ý thanh theo mode. Gợi ý tính từ trạng thái đang hiển thị và phương thức hiện tại; không liệt kê hướng dẫn Telex khi VNI đang chọn.

Mặc định chip hướng dẫn thụ động, không lấy focus khỏi editor. Nếu bật thao tác click chip thì phải gửi remaining_keys qua cùng pipeline, kèm token_id/generation; khi context đã đổi thì bỏ thao tác. Không chèn thẳng glyph vào tài liệu bỏ qua engine. Overlay Windows là trách nhiệm adapter, không thuộc lõi.

## 8. Giọng nói sau Space

Phần này là đọc văn bản ra tiếng, không phải nhập giọng nói.

- Mặc định speech_enabled=false.
- Space sau một token/cụm macro tạo một SpeechRequested với **kết quả cuối đã commit thành công**.
- “ko” + Space → hiển thị “không ”, payload đọc “không”.
- “tphcm” + Space → payload đọc “thành phố hồ chí minh”, một request cho cả expansion.
- Không đọc phím thô, không đọc phần đang compose, không phát lại ở mỗi lần chỉnh dấu.
- Space lặp khi không có nội dung mới không tạo request.
- Phím Enter/Tab không đọc theo mặc định. FocusChanged, paste, undo, toggle mode không được giả thành Space.
- Dấu câu có thể commit token trước Space; giữ một pending speech fragment giới hạn đến Space kế tiếp trong cùng context. “xin,” + Space đọc “xin”. Không sửa lại chữ đã commit để phục vụ phát âm.
- Khi chế độ Việt tắt, mặc định không phát âm. Hồ sơ app được phép tắt giọng nói riêng.
- Core chỉ xuất sự kiện. Provider API/offline voice, credential, queue, timeout, cancel và audio worker thuộc speech subsystem.
- Một event_id chỉ phát một lần; proposal retry hoặc thông báo UI không được phát âm trùng.

Token/range bị loại vì trường mật khẩu, app bị loại trừ hoặc thiếu quyền truy cập không tạo sự kiện đọc. Đây là gating của adapter trước engine, không phải kiểm tra nội dung mật khẩu.

## 9. Tính xác định và chống lỗi lặp chữ

Các thuộc tính bắt buộc:

1. Cùng config snapshot + semantic seed + ordered events → cùng kết quả và cùng proposals.
2. ApplyAccepted của cùng edit_id là idempotent; không chèn lặp.
3. Injected events của adapter không quay vào đường phím vật lý.
4. Proposal của generation cũ không được áp dụng vào focus mới.
5. Consume key phải phối hợp với apply plan; không vừa để phím gốc đi qua vừa chèn lại toàn bộ chữ.
6. Event order được giữ; một hàng đợi có giới hạn, không race giữa UI, speech worker và keyboard handler.
7. Lỗi adapter không được diễn giải thành engine “mất dấu”; báo mã lỗi có cấu trúc, không log văn bản đã gõ mặc định.
8. Kiểm thử tiếng Việt thành công không chứng minh tương thích mọi app. Engine tests, adapter tests và manual app matrix là ba lớp riêng.

Không hứa mọi lỗi trong ảnh người dùng đều đến từ cùng nguyên nhân. Các lỗi “naày”, “lôỗi”, “tiêếng” có thể tái hiện khi ký tự gốc chưa bị thay đúng hoặc có hai consumer. V1 phải có regression integration mô phỏng đúng các race đó.

## 10. Bộ kiểm thử đi kèm

**tests/golden_cases.json** có ba tier:

- core: logic chuyển phím, thanh, escape, xóa grapheme, gợi ý.
- pipeline: macro, commit, TTS, đổi mode và cấu hình snapshot.
- integration_contract: apply/retry, ownership, focus, paste, selection và injection. Phải chạy bằng fake adapter có revision/range; không giả các ca này đã kiểm chứng Chrome/Word thật.

Quy ước:

- Trường config là cấu hình đầy đủ cho mỗi case; fixture macro_rows nếu có là snapshot đầu vào.
- type=text: phát từng Unicode scalar như TextKey, giữ order.
- type=key: key có thể SPACE, BACKSPACE, ENTER, TAB; count mặc định 1.
- type=assert: kiểm tra ngay trạng thái text/caret/phase/suggestions, không tạo input.
- type=paste: pass-through literal, đóng token cũ theo adapter.
- type=set_mode: đổi kiểu/chế độ theo quy tắc commit cấu hình cũ.
- Các sự kiện integration được mô tả tường minh trong case, không tự coi là keystroke.
- expected.document là **toàn văn bản trong fake editor** kể cả Space; expected.active_text là token đang mở.
- expected.speech là danh sách payload theo đúng thứ tự; nếu không có trường đó thì case không kiểm tra speech.
- expected.assertions là invariant cần adapter runner assert ngoài giá trị chuỗi.

Chỉ kiểm tra cuối cùng là chưa đủ. Các case escape và ownership có assert trung gian để bắt lỗi khi chuỗi cuối tình cờ đúng. Không biến bộ dữ liệu này thành implementation bằng cách hardcode nguyên chuỗi test.

Các lỗ hổng phải bổ sung trước phát hành: corpus âm tiết đầy đủ đã rà soát, fuzz Unicode/control events, TSF selection đổi trong edit session, x86 app trên Windows x64, Word/Chrome/Firefox/Terminal thật, nhiều màn hình/DPI, app chạy elevated, clipboard bị thay ngoài app, tình huống provider speech chậm/hỏng.

## 11. Nguồn tham chiếu

- **[S1] UniKey — tài liệu chính thức, phần Telex/VNI và các tùy chọn gõ:** https://www.unikey.org/support/ukmanual.html . Tài liệu cũ dùng để đối chiếu ánh xạ phím, không suy diễn tình trạng tương thích Windows hiện tại.
- **[S2] Unicode Standard Annex #29 — Text Segmentation:** https://www.unicode.org/reports/tr29/ . Tham chiếu cách xác định grapheme cho thao tác sửa.
- **[S3] Unicode Standard Annex #15 — Normalization Forms:** https://www.unicode.org/reports/tr15/ . Tham chiếu NFC.

Các mặc định, state machine, quy trình escape toàn token, giới hạn bộ nhớ, macro trigger và TTS ở trên là **quyết định thiết kế cho sản phẩm đang xây**, không phải trích nguyên văn tài liệu của bên khác.
