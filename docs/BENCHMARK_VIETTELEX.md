# Đo Én Key trên bộ kiểm thử công khai của VietTelex

**Nguồn dữ liệu:** `telex_test_suite.csv` của VietTelex (MIT License, © 2026 Phil Trinh),
commit `e85d5d8b0ebceb1b6beec04f82383e66abb286ec`,
<https://github.com/ptrinh/VietTelex/blob/e85d5d8b0ebceb1b6beec04f82383e66abb286ec/TelexCore/Tests/TelexCoreTests/Resources/telex_test_suite.csv>.
Dữ liệu **không** được đưa vào repo hay bộ cài; công cụ đọc file khi chạy.

**Công cụ:** `bgtv_suite_bench` (`tests/core/suite_bench.cpp`).

```
bgtv_suite_bench <telex_test_suite.csv> [failures.tsv]   # chấm 9.164 dòng
bgtv_suite_bench --vn <file UTF-8>...                    # an toàn tiếng Việt: mọi từ có dấu phải gõ ra đúng
```

**Cách chấm:**
- Mỗi ký tự là một phím, đi qua cùng `FakeAdapter` của golden runner (engine thật, editor giả).
- Cuối từ gõ thêm Space để chốt.
- So văn bản thu được (bỏ dấu cách cuối) với `expected_output`; đáp án dạng `hóa / hoá` chấp nhận cả hai.
- Tùy chọn: mặc định của app (Telex, kiểm tra chính tả + khôi phục bật, không gõ tắt, không tự viết hoa).

## Kết quả (2026-11-28, cùng máy, cùng bộ dữ liệu 9.164 dòng)

| Nhóm | Én Key trước | Én Key sau | VietTelex (tự báo, 2026-10-30) |
|---|---|---|---|
| `transform` (từ Việt) | 408/427 | **410/427** | 410/410 |
| `keep_as_typed` (Anh, không đổi) | 373/373 | **373/373** | 371/371 |
| `restore_raw` (Anh bị biến → khôi phục) | 6.436/7.251 (88,8%) | **7.083/7.251 (97,7%)** | 7.136/7.218 (98,9%) |
| `ambiguous_needs_context` | 16/1.047 | **20/1.047** | 626/1.047 (có ngữ cảnh câu) |
| `cancel_keep_composed` | 63/66 | **63/66** | — |
| Tổng | 7.296 (79,6%) | **7.949 (86,7%)** | — |

Số của VietTelex lấy từ `docs/REGRESSION.md` của họ, chạy bằng harness và engine Swift của họ;
mẫu số hơi khác vì mỗi đợt họ thêm/bớt dòng.

## Thay đổi trong Én Key (không dùng từ điển tiếng Anh)

1. **Tiền tố vần phải khớp cả dấu mũ/móc.** `ơe`, `âi` không còn được coi là tiền tố của `oe`, `ai`.
   Ví dụ: power, await.
2. **Vần mở không nhận phụ âm cuối:** ai, ao, au, ay, âu, ây, eo, êu, ia, iu, oi, ôi, ơi, ui, ưi, ưu, ua, ưa, uơ, iêu, oai, uôi, ươi…
   Ví dụ: coins, aims.
3. **i/y không đi với ng/c; nh/ch chỉ đi sau a, ê, i, y.** Ví dụ: things, disc, misc.
4. **Chốt từ khi âm tiết chưa trọn thì trả phím gốc.** Ví dụ: `úe`, `ẻu`, `lă` (ă/â/iê/uô/ươ… cần phụ âm cuối).
   - Chữ cái đứng riêng (`â`, `ă`) và vần đứng riêng (`ươ`, `iê`) vẫn giữ nguyên.
5. **Phím thanh gõ đôi liền nhau ở giữa từ, sau đó còn chữ** (`office`, `current`, `possess`, `tariff…`): trả phím gốc.
   - Gõ đôi ở cuối từ (`mixx` → mix) vẫn là hủy dấu.
   - Phím dấu mũ gõ ba (`gooogle` → google, `DDDR`) vẫn như cũ.

**Kiểm tra an toàn:**
- golden 237/237 (thêm 16 ca `SPELL-*`), corpus 120/120, property tests đạt.
- `--vn` trên 1.186 từ có dấu trong tài liệu dự án: không hỏng thêm từ thật nào.
  - Các ca còn lệch là ví dụ cố ý gõ sai trong tài liệu, kiểu đặt dấu mới (hoà) hoặc phụ âm cuối "k" (Đắk Lắk, đang tắt), vốn đã như vậy từ trước.
- Gõ thật trong Notepad: office, power, user, coins, người, thích đều đúng.

## Còn khác VietTelex

- **`ambiguous_needs_context` (1.027 ca).** VietTelex lật ngược dựa vào từ trước đó là tiếng Anh (`his` → hí, trừ khi đang trong câu tiếng Anh).
  - Én Key chưa có tính năng ngữ cảnh câu, nên giữ tiếng Việt.
  - Đây là khoảng cách lớn nhất.
- **Từ tiếng Anh trùng hình dạng âm tiết Việt hợp lệ** (`more` → mỏe, `post` → pót, `soon` → sôn, `keep` → kêp, khoảng 130 ca).
  - VietTelex dùng từ điển 757 từ, một phần sinh từ chính bộ kiểm thử này.
  - Én Key chưa có từ điển.
- **Khác chính sách (không phải lỗi):**
  - `w` đứng riêng → ư: VietTelex bật mặc định; Én Key là tùy chọn và đang tắt.
  - Viết tắt tên kiểu `HungfNV` → HùngNV, `HDDND` → HĐND: tính năng VietTelex vừa thêm (commit e85d5d8).
- **Ký tự ranh giới trong mã nguồn** (`/usr/local/bin`, `MAX_SIZE`, `doesn't`): cả hai còn sai một phần.

**Tốc độ:**
- Harness đo khoảng 5,5 µs/phím, tính cả editor giả.
- Độ trễ lõi theo `bgtv_core_props`: p50 khoảng 7 µs, p95 khoảng 11 µs.
- Không so trực tiếp được với con số 0,14 µs/phím của VietTelex (khác máy, khác cách đo).

## Đợt 2: ngữ cảnh câu tiếng Anh + từ điển nhỏ (2026-11-28)

**Từ điển:**
- Tự soạn, độc lập với bộ đề: `src/core/lexicon_en.inc` gồm khoảng 1.900 từ tiếng Anh thông dụng; `src/core/lexicon_vi.inc` gồm khoảng 950 âm tiết Việt thông dụng cần bảo vệ.
- Chỉ tra ở ranh giới từ, không tra trên từng phím.
- **Không import từ nhập nhằng của bộ đề**, vì chúng trùng từ Việt có thật (his = hí, car = cả, there = thể), và lấy từ bộ đề để làm từ điển là "học tủ".

**Luật:**
- Từ đã biến dấu mà phím gõ là một từ tiếng Anh trong danh sách:
  - Nếu dạng Việt không phải âm tiết thông dụng và từ dài ≥ 4 chữ (more → mỏe, post → pót): luôn trả phím gốc.
  - Nếu từ ngắn ≤ 3 chữ hoặc trùng âm tiết thông dụng (his/hí, hair/hải, queen/quên, beer/bể, this/thí): chỉ trả phím gốc khi đang trong câu tiếng Anh.
- Từ đã hủy dấu có chủ ý (`off` → of) luôn được tôn trọng.
- **Câu tiếng Anh** mở khi vừa chốt một từ chắc chắn là tiếng Anh: từ trông như tiếng Việt nhưng đã trả về phím gốc, hoặc từ trong danh sách mà không phải âm tiết Việt thông dụng. Câu đóng khi gặp từ có chữ Việt, Enter, hoặc . ! ?
- Số nhiều chỉ được tính cho gốc từ ≥ 4 chữ (chairs, users). Gốc 3 chữ + s chính là cách gõ dấu sắc (nuts = nút, toos = tố).
- Công cụ `--collisions` liệt kê mọi từ tiếng Anh có dạng Telex là âm tiết Việt hợp lệ; tôi đã rà tay từng từ và thêm vào danh sách bảo vệ những âm tiết người Việt hay gõ đúng bằng các phím đó.

| Nhóm | Sau đợt 1 | Sau đợt 2 |
|---|---|---|
| transform | 410/427 | 410/427 |
| keep_as_typed | 373/373 | 373/373 |
| restore_raw | 7.083 (97,7%) | **7.137 (98,4%)** |
| ambiguous (đứng riêng) | 20/1.047 | 136/1.047 (13,0%) |
| ambiguous (sau một từ tiếng Anh, "please …") | — | 267/1.047 (25,5%) |
| cancel_keep_composed | 63/66 | 63/66 |
| Tổng | 7.949 (86,7%) | **8.119 (88,6%)** |

**Kiểm tra an toàn:**
- golden 245/245 (thêm 8 ca `CTX-*`/`DICT-*`), corpus, property đạt.
- `--vn` 1.188 từ có dấu: không hỏng thêm từ thật (22 ca lệch vẫn như trước).

**Còn thấp ở nhóm nhập nhằng** vì khoảng 3/4 số từ ở đây không có trong từ điển tự soạn: viết tắt, mã (ams, asn, chown, cos, dir…), từ hiếm.
- Mở rộng từ điển sẽ tăng điểm, nhưng mỗi từ thêm vào phải qua `--collisions` để không chặn mất từ Việt.
- VietTelex tự báo 626/1.047, đo bằng harness và ngữ cảnh của họ, với từ điển một phần sinh từ chính bộ đề.
