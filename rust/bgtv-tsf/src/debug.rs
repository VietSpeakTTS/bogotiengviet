//! Opt-in diagnostics for the TIP (off by default).
//!
//! Enabled when the env var BGTV_DEBUG is set or the file %TEMP%\bgtv_tip_debug.on exists; writes
//! %TEMP%\bgtv_tip_debug.txt. Logs control flow only (key class, HRESULTs, panics) - never the
//! characters typed, the virtual-key code or any document text.
use std::io::Write;
use std::sync::OnceLock;

use windows::core::w;
use windows::Win32::System::Environment::GetEnvironmentVariableW;

fn temp_dir() -> String {
    let mut tp = [0u16; 260];
    let n = unsafe { windows::Win32::Storage::FileSystem::GetTempPathW(Some(&mut tp)) } as usize;
    String::from_utf16_lossy(&tp[..n.min(tp.len())])
}

pub fn enabled() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    *ON.get_or_init(|| {
        let on = unsafe { GetEnvironmentVariableW(w!("BGTV_DEBUG"), None) } != 0
            || std::path::Path::new(&(temp_dir() + "bgtv_tip_debug.on")).exists();
        if on {
            install_panic_hook();
        }
        on
    })
}

fn exe_name() -> &'static str {
    static NAME: OnceLock<String> = OnceLock::new();
    NAME.get_or_init(|| {
        std::env::current_exe()
            .ok()
            .and_then(|p| p.file_name().map(|s| s.to_string_lossy().into_owned()))
            .unwrap_or_default()
    })
}

pub fn write(msg: &str) {
    if !enabled() {
        return;
    }
    if let Ok(mut f) = std::fs::OpenOptions::new().append(true).create(true).open(temp_dir() + "bgtv_tip_debug.txt") {
        let t = unsafe { windows::Win32::System::SystemInformation::GetTickCount() };
        let _ = write!(f, "{t:>10} pid={} {} {msg}\r\n", std::process::id(), exe_name());
    }
}

/// Logs panics (message + source location) before catch_unwind at the COM boundary swallows them.
fn install_panic_hook() {
    let prev = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        let loc = info.location().map(|l| format!("{}:{}", l.file(), l.line())).unwrap_or_default();
        let msg = info
            .payload()
            .downcast_ref::<&str>()
            .map(|s| s.to_string())
            .or_else(|| info.payload().downcast_ref::<String>().cloned())
            .unwrap_or_default();
        write(&format!("PANIC at {loc}: {msg}"));
        prev(info);
    }));
}

#[macro_export]
macro_rules! dlog {
    ($($arg:tt)*) => {
        if $crate::debug::enabled() {
            $crate::debug::write(&format!($($arg)*));
        }
    };
}
