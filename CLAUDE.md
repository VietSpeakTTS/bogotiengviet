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

## Project memory (`memory/`)
Read `memory/` at session start. After every change, update the relevant files:
PROGRESS (what was done, commit hash), TASKS (open/done), DECISIONS (new choices, also in root DECISIONS.md),
BUGS (found/fixed), LESSONS (what to do differently), ARCHITECTURE / REQUIREMENTS when they change.
