# Báo cáo kiểm thử — Bộ gõ tiếng Việt 1.0.0

Ngày chạy: 2026-11-28. Máy: AMD Ryzen 7 2700 (16 luồng), 15,9 GB RAM, **Windows 10 Pro build 19042 x64**, DPI 120 (125%).
Toàn bộ kết quả dưới đây là số liệu chạy thật trên máy này; file gốc ở `docs/evidence/`. Mục không chạy ghi **NOT RUN**.

## 1. Core / pipeline (không cần Windows)
| Bộ test | Kết quả |
|---|---|
| Golden fixtures (`tests/golden_cases.json` 151 ca + `tests/advanced_cases.json` 64 ca) qua fake adapter có range/revision | **215/215 PASS** trên x64 và **215/215** trên x86 (core 161, pipeline 40, integration_contract 14) |
| Corpus từ thực tế (`tests/fixtures/corpus_telex_vni.json`, 120 đầu vào Telex/VNI) | **120/120 PASS** |
| Property: 4 kiểu gõ × 3000 chuỗi ngẫu nhiên — deterministic, output NFC, Backspace xóa đúng 1 grapheme | PASS |
| Fuzz 200 000 sự kiện (dấu kết hợp, emoji, ký tự điều khiển, focus/nav, receipt bị từ chối) | PASS, token bị giới hạn |
| plan_id không tái dùng; receipt trùng/cũ không được chấp nhận; receipt cũ không xóa plan mới | PASS |
| Chuyển mã: NFD↔NFC toàn bộ bảng chữ; Unicode→VIQR→Unicode; TCVN3 báo Unsupported | PASS |
| Độ trễ core mỗi phím (Release, 1 020 000 phím) | p50 2,1 µs · **p95 7,9 µs** · p99 ≈ 9 µs (mục tiêu p95 ≤ 200 µs) |

Bug thật được test bắt và đã sửa: `REOPEN-VERIFIED` (seed bị ghi đè), Backspace làm dời dấu của chữ còn lại (property test).

## 2. SQLite (`bgtv_db_tests`): **24/24 PASS**
Bootstrap 0→1 seed đúng 3 macro; xóa seed rồi mở lại không seed lại; `ĐC`/`đc` trùng (casefold tiếng Việt); alias có khoảng trắng bị từ chối; cùng alias khác phạm vi app được phép; match key hồ sơ không phân biệt hoa thường; snapshot JSON round-trip; import TXT xem trước (1 thêm/1 trùng/1 lỗi) + commit trong transaction; export→import = toàn trùng; backup bằng SQLite Online Backup API; verify integrity; restore có bản an toàn; settings còn sau restart; schema mới hơn bị từ chối.

## 3. Giọng nói (`bgtv_speech_tests`, gateway giả lập 127.0.0.1): **19/19 PASS**
200+WAV hợp lệ; header Bearer; body đúng hợp đồng (request_id/vi-VN/wav_pcm16, UTF-8 NFC); 401 → UNAUTHORIZED không retry; 429 → RATE_LIMITED; HTML với HTTP 200 → INVALID_AUDIO; timeout → NETWORK_TIMEOUT sau đúng 1 retry, tổng thời gian có giới hạn (bug thật: WinHTTP không áp timeout chờ header → đã thêm watchdog); 503→200 retry 1 lần; HTTP thường bị từ chối trừ localhost khi bật rõ; DPAPI round-trip; cùng commit id chỉ đọc 1 lần; không có request khi không có commit; lỗi provider không ném ngoại lệ.

## 4. Windows integration — TSF thật (`bgtv_tsf_e2e`, SendInput vào Notepad, đọc lại text)
| Ứng dụng | Build | Kiểu gõ | Kết quả |
|---|---|---|---|
| Notepad x64 (System32) | dev (trước sửa layout) | Telex | **15/15** (2 lần liên tiếp); 1 lần trước đó 14/15 — ca `tphcm` hụt do focus đổi giữa từ (token bị reset đúng thiết kế) |
| Notepad x86 (SysWOW64) — nạp TIP x86 | dev | Telex | **15/15** |
| Notepad x64 | **bản cài từ Setup, sau nâng cấp** | VNI | **14/14** |
| Notepad x86 | **bản cài từ Setup, sau nâng cấp** | VNI | **14/14** |
| Notepad x64 và x86 | **bản cài sau sửa layout (Shift+số)** | Telex | **17/17** mỗi bản (thêm `abc@gmail.com !#$()` và `so 12345`) |
| Ô Gõ thử RichEdit của chính app | bản cài | Telex | Quan sát thủ công qua ảnh chụp: `ow`→`ơ`, thanh gợi ý đổi sang chip dấu thanh |

Ca E2E gồm: dấu cuối/giữa từ, Space chèn đúng 1 lần, escape `dowwnload`, ưu tiên tiếng Việt `mix too`→`mĩ tô`, Backspace grapheme và rebase, gõ tắt `tphcm`/`ko`, `đường`, chữ hoa `Nguyễn`, dấu câu chốt từ, Enter được chuyển tiếp sau khi chốt, không ăn `s` của từ mới, và chuỗi chống lặp `nafy looix tieengs vieetj` → `này lỗi tiếng việt` (không có `naày`/`lôỗi`).
Bug thật tìm ra ở lớp này: layout "Vietnamese" làm hỏng VNI (hàng số ra ă â ê…) → TIP dịch phím theo layout US khi layout hiện hành là tiếng Việt (DECISIONS D-TSF-4). Bug thứ hai cùng gốc: phím không được bộ gõ biến đổi (Shift+2 = `@`, chế độ EN) vẫn đi qua layout Vietnamese → nay đăng ký layout US làm nền và TIP tự chèn ký tự US khi layout hiện hành là tiếng Việt; Telex E2E 17/17 trên build cuối.

## 5. Bộ cài (`docs/evidence/installer_cycle.txt`, `setup_*.log`)
| Ca | Kết quả |
|---|---|
| Cài mới (silent, elevated) | PASS — helper x64/x86 exit 0, InprocServer32 trỏ `Program Files\…\tip\1.0.0.<build>\x64` và `Program Files (x86)\…\x86` |
| EXE chạy asInvoker sau cài | PASS (manifest asInvoker, chạy bằng user thường) |
| Nâng cấp khi đã cài | PASS — thư mục TIP phiên bản mới, đăng ký trỏ sang, dữ liệu (3 macro, method VNI) giữ nguyên |
| Gỡ cài đặt (mặc định giữ dữ liệu) | PASS — COM x64/x86 và CTF x64/x86 của sản phẩm bị xóa, file Program Files/(x86) bị xóa, DB còn, số TIP khác 21→20 (chỉ của mình) |
| Cài lại sau gỡ | PASS — dữ liệu còn, không seed lại |
| Lần đầu: bug sót khóa CTF category khi gỡ | Đã sửa (`ITfInputProcessorProfiles::Unregister`) và kiểm lại PASS |
| Clean VM, UAC bằng tài khoản admin khác, mô phỏng lỗi đăng ký x86, hủy Setup giữa chừng, upgrade khi DLL bị app khóa | **NOT RUN** (chỉ có máy dev; logic rollback có trong script nhưng chưa được kích hoạt bằng lỗi thật) |
| Ký số | **UNSIGNED** (không có chứng thư) |

Setup cuối: `dist\BoGoTiengViet-Setup-1.0.0-x64.exe` 2 958 080 byte, SHA-256 `ba85f50c…510fb` (đủ trong `dist\SHA256SUMS.txt`). Chu trình cài/gỡ ở trên chạy trên bản đóng gói ngay trước đó (khác bản cuối duy nhất một chuỗi mô tả Simple Telex); ctest x64 + golden x86 chạy lại khi đóng gói bản cuối: PASS.

## 6. Hiệu năng đo thật (`docs/evidence/perf.txt`, bản cài)
| Thước đo | Kết quả | Mục tiêu |
|---|---|---|
| Mở Home (start → cửa sổ hiện), 10 lần | lần đầu 137 ms, median 77 ms, max 137 ms | warm ≤ 0,7 s, cold ≤ 1,5 s |
| RAM private khi ở khay | 3,6 MiB (3 macro) | ≤ 40 MiB với 10 000 macro — **10k macro NOT RUN** |
| RAM private khi Home mở | 35,1 MiB | ≤ 100 MiB |
| CPU khi ở khay 60 s | 0 ms CPU (0 %) | < 0,3 % |
| Core mỗi phím | p95 7,9 µs | p95 ≤ 0,2 ms |
| Phím → chữ trong control thật, RAM tăng thêm của TIP trong app | **NOT RUN** | |
| Kích thước Setup | 2,96 MB | < 50 MiB |

## 7. Ma trận tương thích
| Nhóm | Trạng thái |
|---|---|
| Notepad x64 / x86 (Win10 19042) | PASS (E2E tự động) |
| RichEdit trong app | Kiểm tra thủ công qua ảnh, chưa tự động |
| Chrome 158.0.8127.38 — textarea / input / contenteditable | PASS 14/14 · 13/13 · 14/14 (`bgtv_app_e2e`, profile tạm) |
| Edge 158.0.4370.45 — textarea / input / contenteditable | PASS 14/14 · 13/13 · 14/14 |
| Firefox 161.0 — textarea / input / contenteditable | PASS 14/14 · 13/13 · 14/14 |
| WordPad 10.0.19041 (RichEdit) | PASS 14/14 |
| Thanh địa chỉ trình duyệt (omnibox), Word/Excel, VS Code, Windows Terminal, Zalo | **NOT RUN** (không cài / omnibox có tự hoàn thành / Zalo có thể gửi tin thật) |
| App chạy quyền cao (elevated) | **NOT RUN** |
| Password/read-only | Có code gating (compartment + InputScope); **NOT RUN** |
| Game / app bị loại trừ | Logic hồ sơ có test đơn vị; **NOT RUN** trên app thật |
| UWP/AppContainer | Không hỗ trợ (không khai báo IMMERSIVESUPPORT) |
| Windows 11 | **NOT RUN** (máy là Windows 10) |
| Nhiều màn hình / đổi DPI | Chỉ chạy 125% một màn hình; **NOT RUN** |
| SAPI giọng Việt thật | **NOT RUN** — máy không có giọng vi-VN (UI báo đúng "chưa có giọng tiếng Việt") |
| Nhà cung cấp TTS thật | **NOT CONFIGURED** — chỉ có gateway giả lập |

## 8. Chưa làm / hạn chế đã biết
1. Hook tương thích (WH_KEYBOARD_LL) chưa triển khai — UI disabled có lý do; dùng Soạn nổi thay thế.
2. TCVN3 / VNI Windows: disabled vì chưa có bảng ánh xạ đã kiểm chứng.
3. Widget tự vẽ chưa có UI Automation provider (đọc màn hình hạn chế); điều khiển native thì có.
4. Chưa tùy chỉnh cỡ chữ/vị trí thanh gợi ý; click chip không chèn chữ (thụ động).
5. Đổi focus giữa chừng một từ sẽ reset token (thiết kế an toàn) — gõ tắt gõ dở qua lần đổi focus sẽ không bung.
6. Ứng dụng xóa/thay text bằng lập trình khi đang có composition (WM_SETTEXT trên EDIT cũ) có thể làm composition cũ chèn lại — gặp trong harness, không gặp khi người dùng gõ bình thường.
7. Chưa có bản ARM64; chưa ký số.

## Kiểm thử toàn bộ sau module Chụp màn hình (2026-11-28, bản cài 1.0.0, Windows 10 Pro 19042, 1 màn hình 2560×1440 @125%)

| Hạng mục | Kết quả |
|---|---|
| ctest x64: golden, core_properties, db (gồm migration v1→v2, palette), speech, shot (175 kiểm tra) | 5/5 PASS |
| Golden x86 | 221/221 |
| Notepad x64 / x86 (`bgtv_tsf_e2e`) | 21/22 · 21/22 — lỗi đã biết: click chuột giữa lúc soạn trong Notepad/EDIT cũ |
| Chrome 158 textarea / input / contenteditable (`bgtv_app_e2e`) | 15/15 · 14/14 · 15/15 |
| WordPad | 15/15 |
| Module chụp trên bản cài (`bgtv_shot_e2e`): chọn 960×490, 5 công cụ vẽ, undo/redo, gõ Telex vào ô chữ, Ctrl+C (CF_DIB), F3 ghim, Enter, Esc, lưu nhanh, PrintScreen thật, 20 phiên không rò rỉ GDI/USER/handle, CPU nhàn rỗi 0 ms/3 s | 30/30 |
| Bấm qua 6 tab + 8 mục Cài đặt; tab "Chụp ảnh" mở chụp ngay | PASS |

Chưa kiểm thử: nhiều màn hình, DPI 100/150/200%, màn hình dọc, tọa độ âm trên máy thật (chỉ kiểm bằng unit test), HDR, dán ảnh vào ứng dụng khác bằng tay (đã kiểm CF_DIB đọc lại từ clipboard), Windows 11.

## Nhận diện Én Key + website (2026-11-28, bản cài EnKey-Setup-1.0.0-x64.exe)
| Hạng mục | Kết quả |
|---|---|
| ctest x64 (golden, properties, db, speech, shot) · golden x86 | 5/5 · 221/221 |
| enkey.exe Properties: CompanyName ENXanh Labs, FileDescription/ProductName "Én Key - Bộ gõ tiếng Việt", 1.0.0 / 1.0.0.0, LegalCopyright, InternalName EnKey, OriginalFilename enkey.exe | Đúng (đọc VersionInfo) |
| Nâng cấp từ bản "Bộ gõ tiếng Việt": chỉ còn enkey.exe, 1 mục Apps & Features "Én Key - Bộ gõ tiếng Việt" / ENXanh Labs / URLInfoAbout + HelpLink = https://bogotiengviet.com, shortcut Start Menu + Desktop đúng tên, 1 tiến trình | PASS |
| Dữ liệu trước/sau nâng cấp (macro, hồ sơ, bảng màu, cài đặt, phím chụp) | Giống hệt |
| Tên bàn phím TSF trong Windows | "Én Key - Bộ gõ tiếng Việt" |
| Cửa sổ Giới thiệu: nội dung, link website, mở lại không nhân bản, Esc / X đóng, app vẫn chạy | PASS (ảnh: docs/screenshots/about_enkey.png) |
| Link footer mở https://bogotiengviet.com bằng trình duyệt mặc định (Firefox) | PASS |
| Notepad x64 | 21/22 (lỗi click chuột giữa lúc soạn, đã biết) |
| Module chụp (bgtv_shot_e2e) | 30/30 |
Chưa kiểm thử: DPI 100/150/200% cho cửa sổ Giới thiệu (máy chỉ có 125%), mục menu khay bằng chuột thật (đã build, chưa bấm), "Khởi động lại", "Lấy mã màu", gỡ cài đặt bản mới.

## Ngữ cảnh câu tiếng Anh + từ điển (2026-11-28, bản cài EnKey-Setup-1.0.0-x64.exe, UniKey tắt)
| Hạng mục | Kết quả |
|---|---|
| ctest x64 (golden 245/245, properties, db, speech, shot) · golden x86 | 5/5 · 245/245 |
| Notepad x64 / x86 (gồm: I love this game, this → thí, more, hair → hải, queen → quên, love off → love of, office, power, user, coins) | 33/34 · 33/34 (lỗi click chuột khi đang soạn, đã biết) |
| Chrome 158 textarea / input / contenteditable · WordPad | 15/15 · 14/14 · 15/15 · 15/15 |
| Module chụp | 30/30 (lần chạy trước 28/30 do chuột bị tác động trong lúc chạy; chạy lại đạt) |
| Bộ đề VietTelex (bgtv_suite_bench) | 8.119/9.164 (88,6%) — chi tiết docs/BENCHMARK_VIETTELEX.md |

## Viết tắt chữ HOA (2026-11-28)
| Hạng mục | Kết quả |
|---|---|
| ctest x64 (golden 253/253 …) · golden x86 | 5/5 · 253/253 |
| An toàn tiếng Việt (`bgtv_suite_bench --vn`) | không hỏng thêm từ thật; HĐND nay đúng |
| Bộ đề VietTelex | transform 411/427, restore_raw 98,4%, tổng 8.120/9.164 (88,6%) |
| Gõ thật Notepad sau thay đổi này | **Chưa chạy được**: Notepad liên tục mất foreground (Explorer giữ foreground lúc chạy). Lần chạy hoàn chỉnh gần nhất (trước thay đổi này): 33/34 x64 và x86. |
