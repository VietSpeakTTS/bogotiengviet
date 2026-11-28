# Build và đóng gói

## Yêu cầu
- Windows x64, Visual Studio (2022 hoặc 2026) với workload C++ Desktop, Windows SDK 10.0.22621+ (đã dùng 10.0.26100), CMake + Ninja đi kèm VS.
- Inno Setup 6 (chỉ để tạo Setup): `winget install JRSoftware.InnoSetup`.
- Không tải gì khi build: SQLite 3.54.1 đã nằm trong `third_party/sqlite` (xem `VERSION.txt`, kiểm lại bằng `bgtv_sha3sum`).

## Lệnh
```powershell
# x64: core, tests, TIP, helper, EXE (+ chạy toàn bộ test bằng ctest)
pwsh scripts\build.ps1 -Arch x64 -Config Release -Test
# x86: TIP + helper cho ứng dụng 32-bit
pwsh scripts\build.ps1 -Arch x86 -Config Release -Target bgtv_tsf,bgtv_register
# Toàn bộ: build 2 kiến trúc, test, kiểm PE machine, Inno Setup, SHA256SUMS
pwsh scripts\package.ps1          # -> dist\BoGoTiengViet-Setup-1.0.0-x64.exe
```
Thư mục build tách theo kiến trúc: `build\x64-Release`, `build\x86-Release` (không trộn kiến trúc).

## Test
| Lệnh | Nội dung |
|---|---|
| `build\x64-Release\bgtv_golden.exe tests\golden_cases.json tests\advanced_cases.json` | 215 ca fixture (core/pipeline/integration_contract) qua fake adapter |
| `build\x64-Release\bgtv_core_props.exe tests\fixtures\corpus_telex_vni.json` | corpus, property/fuzz, micro-benchmark độ trễ |
| `build\x64-Release\src\platform\windows\app\bgtv_db_tests.exe` | SQLite: migration, seed một lần, trùng alias, import/export, backup/restore |
| `build\x64-Release\src\platform\windows\app\bgtv_speech_tests.exe` | gateway giả lập 127.0.0.1: 401/429/timeout/HTML-200/retry, HTTPS, DPAPI, dedupe |
| `build\x64-Release\src\platform\windows\bgtv_tsf_e2e.exe C:\Windows\System32\notepad.exe` | E2E thật: Notepad + TIP đã đăng ký + broker đang chạy (tắt bộ gõ khác trước) |
| `... bgtv_tsf_e2e.exe C:\Windows\SysWOW64\notepad.exe` | E2E với Notepad 32-bit (TIP x86) |

## Đăng ký thủ công (phát triển)
`pwsh scripts\dev_register.ps1` (1 lần UAC) copy DLL vào `stage\<tag>\` rồi đăng ký x64+x86; `-Unregister` để gỡ.
CLI helper: `bgtv_register --register|--unregister|--verify --scope machine [--module <path>]` — chỉ nhận `bgtv_tsf.dll` cùng thư mục với helper.

## GUID cố định (không đổi giữa các build)
CLSID `{4581DF4B-F78B-4BCB-A4FB-259C615E3E1C}`, profile `{191D0D6D-0FDC-467D-8EB1-2516901FE253}`, compartment `{9830304A-3583-43A3-A780-A5F97B5DADE2}`, langbar `{8C5BA27D-2CC2-4B43-BA95-431A27814387}`, Inno AppId `{C30FD174-9EAF-48D0-811D-A2B0B0D3F18D}`.
