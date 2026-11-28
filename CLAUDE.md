# Bộ gõ tiếng Việt — Project entry

This folder is an implementation handoff, not an already-built native application.
Read `CLAUDE_CODE_PROMPT.md` and `SPEC_BOGOTIENGVIET.md` before implementation.

Key invariants:
- C++20 / Win32 / Direct2D / DirectWrite; SQLite; real TSF x64 and x86 TIP.
- Main executable `bogotiengviet.exe`; installer `BoGoTiengViet-Setup-1.0.0-x64.exe`.
- Follow `reference/gotv.png` with six horizontal tabs; no web runtime in production.
- Core contract and golden fixtures are authoritative over the prototype's small JavaScript engine.
- One adapter owns a context; no duplicate TSF+hook input.
- `dowwnload` -> `download`; displayed-grapheme Backspace; raw alias macro expansion at boundary.
- TTS only receives a confirmed Space commit after macro resolution, never unverified injection.
- Never log global raw typing or persist plaintext API keys.
- Report actual build/test results and untested limitations honestly; fixtures are not passing tests.
- Implement in phases G0–G8 without stopping at a mock UI or skeleton.

## Bộ nhớ dài hạn (`memory/`)
Markdown + Git, tương thích Obsidian (frontmatter YAML, `[[wikilink]]`, mỗi mục là heading có ID như `## BUG-1`, `## D-USR-14`).

| File | Chứa gì | Đọc khi |
|---|---|---|
| `memory/ARCHITECTURE.md` | Thành phần, đường dẫn, luồng, GUID | Sửa code ở vùng chưa quen |
| `memory/REQUIREMENTS.md` | Bất biến + yêu cầu người dùng đã chốt | Thêm/đổi tính năng |
| `memory/DECISIONS.md` | Quyết định (ID `D-*`) | Trước khi sửa code liên quan |
| `memory/PROGRESS.md` | Trạng thái hiện tại + nhật ký phiên | Đầu phiên (chỉ phần "Trạng thái hiện tại") |
| `memory/TASKS.md` | Việc mở / đã xong | Đầu phiên, chọn việc |
| `memory/BUGS.md` | Lỗi (ID `BUG-n`), nguyên nhân, cách sửa | Gặp lỗi, sửa lỗi |
| `memory/LESSONS.md` | Kinh nghiệm kỹ thuật | Trước việc rủi ro (TSF, bộ cài, phát hành) |
| `memory/CHANGELOG.md` | Thay đổi theo phiên bản | Phát hành, viết release note |

**Quy tắc**
1. Bắt đầu phiên mới: đọc phần liên quan của bộ nhớ (thường là `PROGRESS` › Trạng thái hiện tại + `TASKS` › Đang mở).
2. Trước khi sửa code: kiểm tra quyết định cũ — `grep -n -i "<từ khóa>" memory/DECISIONS.md DECISIONS.md docs/DECISIONS.md`.
3. Làm xong: cập nhật `PROGRESS` (việc đã làm + mã commit) và `CHANGELOG` nếu người dùng thấy được thay đổi.
4. Ghi lỗi vào `BUGS` (triệu chứng, nguyên nhân, cách khắc phục); đổi trạng thái khi sửa xong.
5. Lưu kinh nghiệm kỹ thuật có giá trị vào `LESSONS`.
6. Cập nhật `TASKS` (thêm việc chưa xong, tick việc đã xong). Quyết định mới → `DECISIONS` (+ `DECISIONS.md` gốc nếu là quyết định sản phẩm).
7. Commit mã nguồn và bộ nhớ trong cùng một commit.
8. Chỉ push lên GitHub khi người dùng cho phép.
9. Không bao giờ ghi API key, mật khẩu, token hay secret vào bộ nhớ (repo hiện đang public).
10. Sau khi context bị compact: đọc lại phần bộ nhớ liên quan đến việc đang làm.

**Không đọc toàn bộ bộ nhớ.** Dùng bảng trên và `grep` theo ID/từ khóa, chỉ mở phần cần. Cập nhật `updated:` trong frontmatter khi sửa file.
