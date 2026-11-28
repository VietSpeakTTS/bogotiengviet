# Third-party notices

| Component | Version | License | Use |
|---|---|---|---|
| SQLite amalgamation | 3.54.1 (source id 2026-10-16 555e07ef…) | Public domain — https://www.sqlite.org/copyright.html | Statically linked into bogotiengviet.exe |
| Microsoft Visual C++ runtime | MSVC 14.52 (static /MT) | Microsoft Visual Studio license terms for redistributable code | Statically linked |

Build/test-only tools (not shipped): Inno Setup 6 (installer compiler, own license), CMake/Ninja from Visual Studio.

Icons are drawn by the project (vector geometry / generated bitmap); no third-party artwork is included.
Key mappings for Telex/VNI/VIQR follow the publicly documented conventions (UniKey manual, RFC 1456); no third-party implementation code was copied.

## Rust components (bgtv_tsf.dll, bgtv_register.exe)
- windows / windows-core (Microsoft, https://github.com/microsoft/windows-rs) — MIT OR Apache-2.0.
- serde_json, serde (https://github.com/serde-rs) — MIT OR Apache-2.0.
- Rust standard library — MIT OR Apache-2.0.
