---
type: architecture
tags: [enkey, memory, architecture]
aliases: [Kiến trúc]
updated: 2026-11-29
---
# ARCHITECTURE — Én Key 1.0.0

Bản đồ nhanh. Chi tiết: `SPEC_BOGOTIENGVIET.md`, `docs/BUILD.md`. Liên quan: [[REQUIREMENTS]] · [[DECISIONS]]

## Thành phần
| Thành phần | Vị trí | Ngôn ngữ | Ghi chú |
|---|---|---|---|
| Lõi gõ (Telex/VNI/Simple Telex/VIQR, chính tả, macro) | `src/core` | C++20 | Bản Rust 1:1: `rust/bgtv-core` |
| TSF TIP `bgtv_tsf.dll` x64 + x86 | `src/platform/windows/tsf` | C++ | **Bản đang ship** ([[DECISIONS#D-USR-14]]). Bản Rust `rust/bgtv-tsf` có [[BUGS#BUG-1]] |
| Helper đăng ký `bgtv_register.exe` | `src/platform/windows/register` | C++ | Bản Rust: `rust/bgtv-register` |
| App `enkey.exe` (Direct2D/DirectWrite, 7 tab) | `src/platform/windows/app` | C++ | SQLite, TTS gateway, chụp màn hình, i18n 11 ngôn ngữ |
| Dữ liệu | `%LOCALAPPDATA%\BoGoTiengViet\data\bogotiengviet.db` | SQLite 3.54.1 | Schema v2: `database/` |
| Bộ cài | `installer/*.iss` + `scripts/package.ps1` | Inno Setup 6 | `dist/EnKey-Setup-CPP-1.0.0-x64.exe` |
| Website | `web/` | PHP | 11 ngôn ngữ, link GitHub |

## Luồng chính
Phím → TIP (TSF, trong process app đích) → lõi gõ → EditPlan → edit session ghi text → receipt.
TIP ↔ `enkey.exe` qua IPC broker + snapshot JSON. TTS chỉ nhận commit Space đã xác nhận.

## Nguồn thương hiệu duy nhất
`resources/app_info.h` → `app_info.hpp`, `resources/version.rc`, CMake OUTPUT_NAME, Inno Setup (/D). Xem [[DECISIONS#D-USR-7]].

## GUID cố định (không đổi)
CLSID `{4581DF4B-F78B-4BCB-A4FB-259C615E3E1C}` · profile `{191D0D6D-0FDC-467D-8EB1-2516901FE253}` · Inno AppId `{C30FD174-9EAF-48D0-811D-A2B0B0D3F18D}`.

## Repo
GitHub `VietSpeakTTS/bogotiengviet`, nhánh `main` (hiện **public**). Không commit: `build/ dist/ stage/ rust/target/`.
