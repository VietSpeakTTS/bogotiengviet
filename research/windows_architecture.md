# Kiến trúc Windows đã đối chiếu nguồn chính thức

Ngày đối chiếu: 28/11/2026. Tài liệu này là quyết định thiết kế đề xuất cho dự án; các khả năng Windows được dẫn nguồn riêng. Đây chưa phải kết quả build hoặc kiểm thử ứng dụng thực tế.

## 1. Quyết định nền tảng

- Tên hiển thị: **Bộ gõ tiếng Việt**. Tiến trình cấu hình/tray/broker: **`bogotiengviet.exe`**.
- C++20; Win32; Direct2D cho phần vẽ; DirectWrite cho chữ; SQLite C API cho dữ liệu. Không cần Electron, WebView, .NET, Qt, trình duyệt nhúng hoặc AI trong đường xử lý phím.
- Lõi xử lý tiếng Việt là thư viện C++ thuần, dùng chung cho TSF, trình gõ thử và bộ kiểm thử. Đây là lựa chọn triển khai Windows phù hợp yêu cầu hiện tại; kiến trúc Rust + C ABI đã được nhắc trước đó vẫn là hướng mở rộng, không cần thêm Rust chỉ để làm V1.
- **TSF là đường nhập chính**. Phương án tương thích bằng `WH_KEYBOARD_LL` + `SendInput` chỉ bật trong hồ sơ ứng dụng được người dùng chọn hoặc đã kiểm chứng. Không tự đổi đường nhập giữa một từ.
- Bộ phát hành đầu tiên nhắm Windows 11 **x64**, có ma trận kiểm tra riêng cho Windows 10 x64. Không suy ra hỗ trợ ARM64 chỉ vì EXE x64 chạy được qua giả lập. Chưa tuyên bố hỗ trợ mọi trò chơi, màn hình bảo mật hoặc mọi ô nhập.

TSF là mô hình COM cho dịch vụ nhập; Microsoft hướng dẫn dùng TSF cho IME hiện đại. TSF tải DLL của bộ gõ vào ứng dụng sử dụng nó, vì vậy một EXE giao diện không tự thay thế được một text service. DLL còn chịu các giới hạn của ứng dụng chủ, bao gồm môi trường AppContainer. [S1][S2]

## 2. Các thành phần bắt buộc

| Thành phần | Vai trò | Không được làm |
|---|---|---|
| `bgtv_core` static library | Phân tích chuỗi phím, dựng âm tiết, escape, backspace, gợi ý, macro từ snapshot | Không gọi Win32, SQLite, HTTP, âm thanh |
| `bgtv_tsf.dll` x64 | COM TIP cho ứng dụng 64-bit; composition/edit session | Không mở UI cấu hình, không gọi API giọng nói trong callback phím |
| `bgtv_tsf.dll` x86 | Cùng mã nguồn cho ứng dụng 32-bit | Không giả định DLL x64 nạp được vào app x86 |
| `bogotiengviet.exe` x64 | UI 6 trang, tray, quản lý cấu hình, dictionary, broker, giọng nói | Không liên tục quét cửa sổ bằng vòng lặp bận |
| Compatibility adapter | Hook riêng cho app đã chọn; xử lý event được giới hạn | Không nhận cùng một phím với TSF |
| Installer + registration helper | Copy đúng kiến trúc, đăng ký COM/TIP, uninstall/update | Không ghi đè mặc định bàn phím bằng sửa registry trực tiếp |

DLL 32-bit và 64-bit phải được build riêng. WOW64 không làm cho DLL sai kiến trúc nạp được vào tiến trình khác bitness. Microsoft mô tả cài text-service 64-bit dưới Program Files, bản 32-bit dưới Program Files (x86). Giữ cùng CLSID/profile GUID sản phẩm cho hai registry views; dùng tên file giống nhau trong hai thư mục. [S3]

## 3. Tích hợp TSF chính xác

Implement tối thiểu: class factory và COM lifetime; `ITfTextInputProcessorEx`/`ITfTextInputProcessor`; `ITfKeyEventSink`; sink cho focus, text edit, composition và layout; `ITfDisplayAttributeProvider` nếu composition có thuộc tính gạch chân. Chỉ đăng ký những category/capability đã thực hiện và kiểm thử; không bật cờ secure/immersive/COM-less chỉ để xuất hiện được trong danh sách Windows.

Một phiên nhập giữ các trường:

- `session_id`, `focus_generation`, `context_id`, `composition_id`.
- Snapshot cấu hình và từ điển có version.
- Chuỗi input/event của **từ hiện tại** và mô hình kết quả; không ghi lịch sử bàn phím toàn hệ thống.
- Range composition thuộc quyền bộ gõ; trạng thái selection/caret và revision đã biết.
- Operation ID của thay đổi đang chờ; không có hơn một edit operation đang làm thay đổi cùng range.

Luồng phím:

1. `OnTestKeyDown` chỉ quyết định có thể nhận phím, không mutate core.
2. `OnKeyDown` xác định đúng route và context. Phím lệnh như Ctrl+C/Ctrl+V, Alt, navigation không đi qua bộ biến đổi văn bản.
3. Lõi thuần tạo `EditPlan` gồm range revision kỳ vọng, văn bản NFC mới, vị trí caret và commit event tùy trường hợp.
4. Adapter xin read/write edit session qua `ITfContext::RequestEditSession`; chỉ sửa tài liệu trong `ITfEditSession::DoEditSession` với cookie hợp lệ.
5. Trước khi áp dụng, so sánh lại session/generation/range, selection và snapshot text cần thiết. Nếu ngữ cảnh đã thay đổi, hủy plan và reset trạng thái, không xóa mù vùng khác.
6. Commit snapshot core sau khi thao tác thành công. Sự kiện cho giọng nói phát ra **sau** commit, không phát chỉ vì đã thấy Space vật lý.
7. Focus đổi, selection đổi bất ngờ, paste/undo từ app hoặc composition bị app kết thúc: invalidation rõ ràng; không mang buffer cũ sang ô mới.

Microsoft phân biệt kết quả của lời gọi xin edit session và kết quả của session (`phrSession`). Một số notification không cho xin write session đồng bộ. Session bất đồng bộ có thể không được gọi nếu context bị hủy; cleanup phải đúng lifetime. Do đó không coi `RequestEditSession` trả `S_OK` là văn bản đã được thay. [S4][S5]

**Một điểm dễ lỗi trong ô “Gõ thử”:** nếu ô native đã nhận văn bản qua TSF thì không tiếp tục chạy engine lần hai trong `WM_CHAR`/`EN_CHANGE`. Hoặc dùng TSF thật với native editor, hoặc dùng chế độ `OwnedPreview` đi thẳng core và bypass các adapter của chính sản phẩm cho đúng ô đó. Hai route phải được kiểm thử độc lập.

## 4. Đường tương thích và xử lý thiếu xác nhận

`WH_KEYBOARD_LL` chạy trên thread cài hook và cần message loop. Microsoft cảnh báo callback trễ có thể khiến hook bị gỡ mà không thông báo. Tạo dedicated thread, giữ quyết định nhận/pass-through cực ngắn, không đọc DB, gọi UI Automation chậm, mở file, HTTP hoặc phát âm trong callback. [S6]

Trong fallback, vẫn cần quyết định consume/pass-through trong callback; không được chuyển cả quyết định sang worker rồi giả định đã chặn phím. Pure-core bounded computation có thể chạy tại đây; các tác vụ hậu xử lý và I/O chuyển sang worker. Batch output phải có thứ tự và generation; không “sleep rồi backspace” trong callback.

- Gắn `dwExtraInfo` marker nội bộ khi inject; kiểm tra marker và `LLKHF_INJECTED` để không tự xử lý lại output của mình. Chính sách đối với bàn phím ảo/assistive input phải riêng, không coi mọi injected event là độc hại.
- Chỉ có một route được phép viết vào document tại một thời điểm. Profile chọn `TSF`, `Compatibility` hoặc `Disabled`; việc chuyển route commit/reset phiên hiện tại.
- Hook chỉ có trách nhiệm ở các profile fallback. Với app TSF, hook không chặn ký tự.
- Reopen từ cũ chỉ khi xác minh được range/caret/text. Mặc định tắt chức năng này cho fallback không đọc được context.
- `SendInput` trả số event được đưa vào input stream, **không phải xác nhận ứng dụng đã cập nhật text**. Không gọi một khoảng delay cấu hình là “Chrome ACK”. Delay chỉ là heuristic; cần kiểm chứng riêng theo app/build. [S7]
- UIPI chỉ cho inject vào ứng dụng cùng hoặc thấp hơn integrity level. Không chạy toàn bộ bộ gõ thường trực bằng administrator để che vấn đề này, không chỉnh bảo mật hệ thống. Khi bị chặn: thông báo trạng thái phù hợp, cho dùng đường được hỗ trợ hoặc ô soạn riêng/copy. [S7]
- Nếu thiếu readback đáng tin cậy, không tuyên bố sửa được mọi lỗi lặp dấu; ưu tiên ngừng sửa khi mất đồng bộ, giữ phím mới và tránh xóa nhầm văn bản.

## 5. Thanh gợi ý tập gõ

Trong TSF, lấy geometry của range/caret bằng `ITfContextView::GetTextExt` dưới read edit session. API trả screen coordinates; `TS_E_NOLAYOUT`, rectangle rỗng hoặc clipped là những trạng thái cần xử lý. Khi chưa có layout thì hoãn hoặc ẩn bar, không đặt tùy tiện tại góc màn hình. [S8]

Fallback có thể thử `GetGUIThreadInfo` cho caret native, sau đó `MapWindowPoints` sang screen. `rcCaret` là tọa độ theo cửa sổ caret và có thể gồm padding; cũng có thể không có handle hợp lệ trong lúc mất focus. Đây không phải API tìm caret phổ quát cho mọi editor. UI Automation chỉ là tùy chọn kiểm chứng theo loại control, có deadline và nằm ngoài callback phím. [S9]

Overlay dùng cửa sổ nhỏ `WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW`, hiển thị bằng thao tác không activate; xử lý `WM_MOUSEACTIVATE` để không cướp focus. Bám work area của monitor, đổi xuống dưới caret khi không đủ chỗ phía trên, xử lý màn hình có tọa độ âm. Kiểu `WS_EX_NOACTIVATE` hỗ trợ mục tiêu không thành foreground khi click, nhưng developer vẫn phải tránh gọi API activate. [S10]

Bar hiển thị cả chữ kết quả và cách gõ: `ơ = o + w`, `ô = o + o`; tooltip là thông tin bổ sung. Chip click chỉ áp dụng plan khi session/caret vẫn đúng; không tự gửi phím vào cửa sổ vừa đổi. Nếu click không được bảo đảm ổn định thì gợi ý vẫn đọc được và user gõ phím tiếp theo.

## 6. UI nhẹ và DPI

- UI dựng Win32 thật, giữ native edit/RichEdit cho text entry khi phù hợp; custom painting không đồng nghĩa tự viết toàn bộ text editor.
- Segoe UI/DirectWrite; layout dùng DIP, màu đỏ/ivory theo ảnh được duyệt; size tối thiểu và hàng cuộn khi cần.
- Set `PerMonitorV2` trong manifest; `WM_DPICHANGED` phải relayout và dùng suggested rectangle. API DPI chỉ là fallback khởi tạo trước mọi HWND, không gọi muộn trong tiến trình. [S11]
- Vẽ theo `WM_PAINT`/invalidate cần thiết, không render-loop 60 FPS khi UI đứng yên; cửa sổ ẩn/tray không redraw định kỳ.
- Cache font/text-format/brush resources. Recreate device-dependent resource khi `EndDraw` báo `D2DERR_RECREATE_TARGET`, không tạo mọi brush/render target ở mỗi paint. [S12]
- Keyboard navigation, focus ring, tên control và trạng thái phải đọc được; native controls có lợi về accessibility. Custom controls cần UI Automation provider nếu muốn tương đương native.
- Đặt mục tiêu hiệu năng thành tiêu chí cần đo: core không I/O, không lock tranh chấp; benchmark theo token dài cực trị, 10.000 macro và gõ liên tiếp. Số RAM/CPU chỉ được công bố sau Release build trên máy chuẩn, gồm cả DLL nạp vào các app.

## 7. Threading, IPC và dữ liệu

**UI thread**: HWND, render, tương tác. **Database worker**: một chủ ghi SQLite, migration, import/export. **TTS worker**: HTTP + audio queue. **Compatibility thread**: hook + pure-core bounded decision. **TSF thread**: COM và context thuộc app chủ; không truyền raw COM interface sang thread khác không marshal.

TSF không phải gọi broker đồng bộ ở mỗi phím. `MacroSnapshot` là immutable map/trie đã normalize, publish theo version; đầu từ chụp version, giữa từ không đổi. Update snapshot chỉ ở ranh giới an toàn. Core chỉ tiếp tục với cấu hình cục bộ khi master, ownership và liveness lease còn được xác minh; khi broker/kênh mất hoặc lease hết hạn, clear pending và pass-through. Các tính năng đòi broker báo unavailable, không treo host. Giá trị enabled còn sót trong global compartment không chứng minh broker còn sống; theo dõi disconnect/process termination hoặc lease trên worker ngoài đường phím, đồng bộ với SPEC mục 11.3.

IPC đề xuất là named pipe theo user SID và session, payload nhỏ có version/message type/length/sequence ID; DACL chỉ mở cho đối tượng cần thiết, không endpoint toàn cục cho mọi user. TSF client không có quyền ghi DB trực tiếp. Kênh này là thiết kế đề xuất cần kiểm tra AppContainer: không mở rộng ACL hay vượt sandbox để ép chạy. Với app hạn chế, core hoạt động tại chỗ; macro mới/overlay/API có thể phải giảm cấp theo capability thực tế. [S2]

Không lưu API key trong SQLite plaintext. Credential Manager hoặc DPAPI thuộc user là hướng triển khai. TTS chỉ gửi token/cụm đã commit mà người dùng bật đọc, không gửi toàn tài liệu. Không log raw keys/text mặc định. Mật khẩu, PIN, field private hoặc context disabled: tắt overlay/macro/TTS; tôn trọng compartment keyboard-disabled/empty. Đặc biệt **`IS_PASSWORD` riêng lẻ không phải cơ chế bảo mật**; Microsoft nêu password field nên tắt text services. [S13][S14]

## 8. SQLite đúng cho từ điển

DB user đặt ở `%LOCALAPPDATA%\BoGoTiengViet\data\bogotiengviet.db`, không trong Program Files. `user_version` dùng migration tuần tự. Kiểm tra schema version trước query; migration trong transaction và backup trước thay đổi phá vỡ cấu trúc.

Nên có bảng macro, lexical entries nếu cần, app profiles, settings và migrations hoặc metadata. Macro map cho đường gõ nằm trong RAM; SQLite phục vụ chỉnh sửa/persist. Prepared statements + bind; không ghép alias/value vào SQL; `foreign_keys=ON` trên mọi connection.

Nếu dùng WAL: chỉ cho DB trên local filesystem; một writer với transaction ngắn, busy timeout nằm ở DB worker, không ở thread phím. Readers có thể cùng tồn tại với writer nhưng vẫn chỉ một writer một thời điểm. `-wal` là một phần trạng thái sống của DB; không copy mỗi file `.db` rồi gọi đó là backup đầy đủ. [S15]

Pin một bản SQLite đã vá WAL-reset: nguồn chính thức xác nhận bản sửa có trong **3.51.3 trở lên**, hoặc các backport **3.44.6 / 3.50.7**. Với dự án mới, chọn bản stable đã xác minh có patch, pin chính xác version/checksum; không dùng ngẫu nhiên SQLite cũ có sẵn của môi trường build. Broker vẫn nên serialize write/checkpoint trên DB worker. [S15]

`COLLATE NOCASE` mặc định chỉ fold ASCII. Quyết định V1 của SPEC cho alias Unicode: tạo `alias_key` NFC + quy tắc casefold tiếng Việt/ASCII thống nhất bằng code và unique index `BINARY`; không giả định `Đ` và `đ` tự bằng nhau. Engine, import và DB phải dùng cùng canonicalization. [S16]

Backup dùng SQLite Online Backup API; restore đóng connection, kiểm tra integrity của file tạm, swap an toàn và reload snapshot. Import CSV/JSON không được vô tình thực thi công thức hay SQL; lựa chọn trùng alias rõ: bỏ qua, thay thế, hoặc hủy, không overwrite im lặng. [S17]

## 9. Build, cài đặt, nâng cấp, gỡ

Build CMake hai cấu hình riêng: x64 cho EXE và TIP x64; Win32 cho TIP x86. Dùng Windows SDK và MSVC đã pin trong tài liệu build. Release bật tối ưu; Debug bật assertions và test harness. Pin SQLite source/version/checksum; không tải “latest” mỗi lần build.

Có thể dùng static CRT `/MT` để giảm yêu cầu runtime cài riêng. CMake `MSVC_RUNTIME_LIBRARY` hỗ trợ cấu hình này; phải dùng đồng nhất cho các thư viện liên kết vào mỗi binary. Không cấp phát STL/heap bên module A rồi giải phóng ở module B; core static trong mỗi adapter, IPC chỉ truyền định dạng dữ liệu ổn định. [S18]

Bộ cài đề xuất: Inno Setup, tên **`bogotiengviet-setup-x64.exe`**. Dùng chế độ cài 64-bit; bản đầu chỉ phát hành native x64 OS thì khai báo `ArchitecturesAllowed=x64os`, không `x64compatible` để vô tình quảng cáo hỗ trợ app ARM64-native khi chưa có TIP ARM64. `x64compatible` bao gồm cả ARM64 chạy x64 giả lập. [S19]

Các bước installer cần Claude Code thực hiện:

1. Kiểm tra kiến trúc và dung lượng, dừng đúng tiến trình của sản phẩm nếu người dùng đồng ý. Không kill các app đang nhập liệu.
2. Copy EXE và TIP x64 vào thư mục sản phẩm ở Program Files; TIP x86 vào Program Files (x86); versioned DLL dirs giúp nâng cấp khi DLL cũ còn được app chủ nạp.
3. Đăng ký COM đúng registry view với helper đúng bitness. Đăng ký profile bằng `ITfInputProcessorProfileMgr::RegisterProfile`, LANGID tiếng Việt, CLSID/profile GUID ổn định; category do `ITfCategoryMgr` quản lý. Kiểm tra mọi HRESULT và rollback phần đã thành công khi lỗi. [S20][S21]
4. Kích hoạt cho đúng user/session qua quy trình user-level. Không tạo DB user dưới tài khoản admin khác nếu setup được elevate bằng tài khoản đó. EXE lần chạy đầu tạo dữ liệu của người đang dùng.
5. Hướng dẫn chọn “Bộ gõ tiếng Việt” bằng thiết lập Windows/Win+Space. Không tự sửa registry đặt default keyboard. [S2]
6. Shortcut Start menu; startup with Windows là checkbox rõ ràng, mặc định theo spec sản phẩm. Runtime thường chạy `asInvoker`, setup đăng ký machine-level có UAC khi cần.
7. Upgrade giữ DB/macros, kiểm tra schema compatibility, backup trước migration, ghi nhật ký cài đặt không chứa text người dùng.
8. Uninstall unregister đúng CLSID/profile/categories của sản phẩm; gỡ startup/tray/shortcuts. Giữ từ điển user mặc định và có tùy chọn xóa dữ liệu rõ ràng. DLL đang được host nạp có thể cần restart/logoff/reboot; không hứa thay nóng trong mọi app.

Inno `regserver` thực hiện DllRegisterServer/DllUnregisterServer với bitness xác định; `restartreplace` là tùy chọn xử lý file đang dùng nhưng không hoạt động như nhau ở cài không admin. Nếu chọn helper registration riêng thì không đồng thời dùng regserver cho cùng thao tác để tránh đăng ký hai lần. [S22]

## 10. Nghiệm thu adapter trước khi tuyên bố ổn định

Tạo kiểm thử tự động core riêng với goldens; kiểm thử Windows là một gate riêng gồm Notepad/RichEdit x64 và x86, browser input/textarea/contenteditable, Word, VS Code, terminal, dialog Win32, ô search và app chạy elevated. Ghi phiên bản Windows/app, route, testcase và kết quả thực đo.

Các tình huống bắt buộc: gõ nhanh; giữ phím autorepeat; backspace; Ctrl+Z/redo; chọn đoạn rồi gõ; click giữa từ; alt-tab; paste trong composition; sleep/resume; đổi layout; DPI 100/125/150/200%; hai monitor; callback/layout fail; broker restart; macro reload; app đóng khi edit session chờ; đổi app trong lúc fallback output đang xếp hàng; password/private field; overlay click nhưng focus không đổi.

Các chuỗi cần chống lặp rõ ràng: `naày`, `lôỗi`, `tiêếng` do output được nhận lại hoặc replace cũ lệch; phải lưu test tái hiện event order thực, không chỉ một test `tieengs → tiếng` rồi kết luận đã fix hệ thống.

## Nguồn chính thức

- [S1] Microsoft TSF: https://learn.microsoft.com/en-us/windows/win32/tsf/text-services-framework
- [S2] Microsoft IME requirements: https://learn.microsoft.com/en-us/windows/apps/develop/input/input-method-editor-requirements
- [S3] Microsoft 64-bit TSF considerations: https://learn.microsoft.com/en-us/windows/win32/tsf/64-bit-platform-considerations
- [S4] RequestEditSession: https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontext-requesteditsession
- [S5] ITfEditSession: https://learn.microsoft.com/en-us/windows/win32/api/msctf/nn-msctf-itfeditsession
- [S6] LowLevelKeyboardProc: https://learn.microsoft.com/en-us/windows/win32/winmsg/lowlevelkeyboardproc
- [S7] SendInput: https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput
- [S8] GetTextExt: https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontextview-gettextext
- [S9] GetGUIThreadInfo: https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getguithreadinfo
- [S10] Extended window styles: https://learn.microsoft.com/en-us/windows/win32/winmsg/extended-window-styles
- [S11] DPI awareness: https://learn.microsoft.com/en-us/windows/win32/hidpi/high-dpi-desktop-application-development-on-windows
- [S12] Direct2D draw/device lifetime: https://learn.microsoft.com/en-us/windows/win32/learnwin32/drawing-with-direct2d
- [S13] InputScope: https://learn.microsoft.com/en-us/windows/win32/api/inputscope/ne-inputscope-inputscope
- [S14] Predefined compartments: https://learn.microsoft.com/en-us/windows/win32/tsf/predefined-compartments
- [S15] SQLite WAL: https://www.sqlite.org/wal.html
- [S16] SQLite collations: https://www.sqlite.org/datatype3.html#collating_sequences
- [S17] SQLite backup API: https://www.sqlite.org/backup.html
- [S18] CMake MSVC runtime: https://cmake.org/cmake/help/latest/prop_tgt/MSVC_RUNTIME_LIBRARY.html
- [S19] Inno architecture identifiers: https://jrsoftware.org/inno-setup/documentation/topic_archidentifiers.htm
- [S20] Text service registration: https://learn.microsoft.com/en-us/windows/win32/tsf/text-service-registration
- [S21] RegisterProfile: https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfinputprocessorprofilemgr-registerprofile
- [S22] Inno Files section: https://jrsoftware.org/inno-setup/documentation/topic_filessection.htm

